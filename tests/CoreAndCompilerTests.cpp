#include "codegen/CSharpComponentBackend.h"
#include "core/BlueprintClipboard.h"
#include "core/BlueprintGraph.h"
#include "core/BlueprintSearch.h"
#include "core/CoreNodes.h"
#include "core/GraphRefactor.h"
#include "core/NodeCatalog.h"
#include "core/TypeSystem.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTextStream>

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{

using namespace LogicGraph::Core;
using namespace LogicGraph::Codegen;

void check(bool cond, const char *expr, int line)
{
	if (!cond)
	{
		throw std::runtime_error(
			std::string("Check failed at line ") + std::to_string(line) + ": " + expr);
	}
}

#define LG_CHECK(expr) check(static_cast<bool>(expr), #expr, __LINE__)

void testTypeSystem()
{
	const TypeRegistry types = TypeRegistry::createDefault();

	// Exec is strictly isolated from data types (even core.any)
	LG_CHECK(types.canConnect(QStringLiteral("core.exec"), QStringLiteral("core.exec")));
	LG_CHECK(!types.canConnect(QStringLiteral("core.exec"), QStringLiteral("core.any")));
	LG_CHECK(!types.canConnect(QStringLiteral("core.float"), QStringLiteral("core.exec")));

	// Subtyping and coercions
	LG_CHECK(types.isSubtypeOf(QStringLiteral("unigine.object"), QStringLiteral("unigine.node")));
	LG_CHECK(types.canConnect(QStringLiteral("unigine.object"), QStringLiteral("unigine.node")));
	LG_CHECK(!types.canConnect(QStringLiteral("unigine.node"), QStringLiteral("unigine.object")));

	LG_CHECK(types.canConnect(QStringLiteral("core.int"), QStringLiteral("core.float")));
	LG_CHECK(types.canConnect(QStringLiteral("core.float"), QStringLiteral("core.string")));
	LG_CHECK(!types.canConnect(QStringLiteral("core.bool"), QStringLiteral("unigine.vec3")));

	LG_CHECK(types.formatCoercionCSharp(QStringLiteral("core.int"), QStringLiteral("core.float"), QStringLiteral("idx"))
		== QStringLiteral("(float)(idx)"));
	LG_CHECK(types.formatCoercionCSharp(QStringLiteral("core.float"), QStringLiteral("core.string"), QStringLiteral("spd"))
		.contains(QStringLiteral("InvariantCulture")));

	// Literal formatting
	LG_CHECK(types.formatLiteralCSharp(QStringLiteral("core.bool"), true) == QStringLiteral("true"));
	LG_CHECK(types.formatLiteralCSharp(QStringLiteral("core.float"), 3) == QStringLiteral("3.0f"));
	LG_CHECK(types.formatLiteralCSharp(QStringLiteral("core.double"), 5) == QStringLiteral("5.0"));
	LG_CHECK(types.formatLiteralCSharp(QStringLiteral("core.string"), QStringLiteral("hi \"world\"\n"))
		== QStringLiteral("\"hi \\\"world\\\"\\n\""));
	LG_CHECK(types.formatLiteralCSharp(QStringLiteral("unigine.vec3"), QJsonArray{0, 1.5, -2})
		== QStringLiteral("new Vec3(0.0, 1.5, -2.0)"));
	LG_CHECK(types.formatLiteralCSharp(QStringLiteral("unigine.input_key"), QStringLiteral("SPACE"))
		== QStringLiteral("Input.KEY.SPACE"));
	LG_CHECK(types.formatLiteralCSharp(QStringLiteral("unigine.fvec3"), QJsonArray{1, 2.5, -3})
		== QStringLiteral("new vec3(1.0f, 2.5f, -3.0f)"));

	// TypeRegistry JSON round-trip
	const QJsonObject typesJson = types.saveToJson();
	TypeRegistry reloadedTypes;
	QString err;
	LG_CHECK(reloadedTypes.loadFromJson(typesJson, &err));
	LG_CHECK(reloadedTypes.allTypes().size() == types.allTypes().size());
	LG_CHECK(reloadedTypes.canConnect(QStringLiteral("unigine.fvec3"), QStringLiteral("unigine.vec3")));
}

void testNodeCatalogRoundTripAndSearch()
{
	const TypeRegistry types = TypeRegistry::createDefault();
	NodeCatalog catalog;
	registerCoreNodes(catalog);

	const size_t coreCount = catalog.allNodes().size();
	LG_CHECK(coreCount >= 40);

	// Register an external declarative node via JSON (same pipeline as API indexer)
	QJsonObject extPinIn;
	extPinIn[QStringLiteral("id")] = QStringLiteral("node");
	extPinIn[QStringLiteral("displayName")] = QStringLiteral("Target");
	extPinIn[QStringLiteral("direction")] = QStringLiteral("in");
	extPinIn[QStringLiteral("kind")] = QStringLiteral("data");
	extPinIn[QStringLiteral("typeId")] = QStringLiteral("unigine.node");

	QJsonObject extNode;
	extNode[QStringLiteral("id")] = QStringLiteral("ext.custom.touch_node");
	extNode[QStringLiteral("title")] = QStringLiteral("Touch Custom Node");
	extNode[QStringLiteral("category")] = QStringLiteral("Custom");
	extNode[QStringLiteral("isPure")] = false;
	extNode[QStringLiteral("pins")] = QJsonArray{
		QJsonObject{{QStringLiteral("id"), QStringLiteral("exec")}, {QStringLiteral("direction"), QStringLiteral("in")}, {QStringLiteral("kind"), QStringLiteral("exec")}, {QStringLiteral("typeId"), QStringLiteral("core.exec")}},
		extPinIn,
		QJsonObject{{QStringLiteral("id"), QStringLiteral("exec")}, {QStringLiteral("direction"), QStringLiteral("out")}, {QStringLiteral("kind"), QStringLiteral("exec")}, {QStringLiteral("typeId"), QStringLiteral("core.exec")}}
	};
	extNode[QStringLiteral("binding")] = QJsonObject{
		{QStringLiteral("kind"), QStringLiteral("stmt")},
		{QStringLiteral("templateText"), QStringLiteral("Log.MessageLine(({node}).Name);")}
	};

	QJsonObject catalogPatch;
	catalogPatch[QStringLiteral("nodes")] = QJsonArray{extNode};
	QString err;
	LG_CHECK(catalog.loadFromJson(catalogPatch, &err));

	const QJsonObject exported = catalog.saveToJson();
	NodeCatalog reloaded;
	LG_CHECK(reloaded.loadFromJson(exported, &err));
	LG_CHECK(reloaded.allNodes().size() == coreCount + 1);
	LG_CHECK(reloaded.findNode(QStringLiteral("ext.custom.touch_node")) != nullptr);

	// Type-filtered search: dragging from unigine.vec3 output should include Break Vec3 / World Translate
	const auto vecMatches = reloaded.searchNodes(QString(), &types, QStringLiteral("unigine.vec3"), {});
	const bool hasBreakVec3 = std::any_of(vecMatches.begin(), vecMatches.end(), [](const NodeDescriptor *d) {
		return d->id == QStringLiteral("core.vec3.break");
	});
	const bool hasAddFloat = std::any_of(vecMatches.begin(), vecMatches.end(), [](const NodeDescriptor *d) {
		return d->id == QStringLiteral("core.math.add_float");
	});
	LG_CHECK(hasBreakVec3);
	LG_CHECK(!hasAddFloat);
}

BlueprintDocument buildSampleBlueprintMover()
{
	BlueprintDocument doc;
	doc.className = QStringLiteral("SampleBlueprintMover");
	doc.variables = {
		{QStringLiteral("var_speed"), QStringLiteral("speed"), QStringLiteral("core.float"), 3.5, true, QStringLiteral("Movement"), QStringLiteral("Units per second")},
		{QStringLiteral("var_active"), QStringLiteral("isActive"), QStringLiteral("core.bool"), true, true, QStringLiteral("Movement"), QString()},
		{QStringLiteral("var_axis"), QStringLiteral("moveAxis"), QStringLiteral("unigine.vec3"), QJsonArray{0.0, 1.0, 0.0}, true, QStringLiteral("Movement"), QString()},
		{QStringLiteral("var_pulses"), QStringLiteral("pulseCount"), QStringLiteral("core.int"), 3, true, QStringLiteral("Effects"), QString()}
	};

	FunctionGraph &g = doc.eventGraph();

	// Event Init -> DoOnce -> ForLoop (0..pulseCount-1) -> Log("Pulse " + index)
	const quint64 nInit = g.addNode(QStringLiteral("core.event.init"), QPointF(0, 0));
	const quint64 nDoOnce = g.addNode(QStringLiteral("core.flow.do_once"), QPointF(240, 0));
	const quint64 nFor = g.addNode(QStringLiteral("core.flow.for_loop"), QPointF(480, 0));
	const quint64 nGetPulses = g.addNode(QStringLiteral("core.var.get"), QPointF(240, 140), {{QStringLiteral("variableId"), QStringLiteral("var_pulses")}});
	const quint64 nSubOne = g.addNode(QStringLiteral("core.math.sub_int"), QPointF(360, 140));
	if (auto *subNode = g.findNode(nSubOne))
		subNode->pinDefaultValues.insert(QStringLiteral("b"), 1);

	const quint64 nConcat = g.addNode(QStringLiteral("core.string.concat"), QPointF(720, 120));
	if (auto *concatNode = g.findNode(nConcat))
	{
		concatNode->pinDefaultValues.insert(QStringLiteral("a"), QStringLiteral("Pulse #"));
		concatNode->pinDefaultValues.insert(QStringLiteral("separator"), QStringLiteral(""));
	}
	const quint64 nLogPulse = g.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(940, 0));
	const quint64 nLogInitDone = g.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(720, -100));
	if (auto *doneLog = g.findNode(nLogInitDone))
		doneLog->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("Init loop finished"));

	g.addWire(nInit, QStringLiteral("exec"), nDoOnce, QStringLiteral("exec"));
	g.addWire(nDoOnce, QStringLiteral("completed"), nFor, QStringLiteral("exec"));
	g.addWire(nGetPulses, QStringLiteral("value"), nSubOne, QStringLiteral("a"));
	g.addWire(nSubOne, QStringLiteral("result"), nFor, QStringLiteral("last"));
	g.addWire(nFor, QStringLiteral("body"), nLogPulse, QStringLiteral("exec"));
	g.addWire(nFor, QStringLiteral("index"), nConcat, QStringLiteral("b")); // int -> string auto-coercion!
	g.addWire(nConcat, QStringLiteral("result"), nLogPulse, QStringLiteral("message"));
	g.addWire(nFor, QStringLiteral("completed"), nLogInitDone, QStringLiteral("exec"));

	// Event Update -> Sequence
	//   Then 0 -> Branch(isActive)
	//               True  -> WorldTranslate(moveAxis * (speed * Game.IFps)) -> MergeLog
	//               False -> FlipFlop -> MergeLog (diamond reconvergence!)
	//   Then 1 -> Branch(IsKeyPressed(R)) -> DoOnce.Reset
	const quint64 nUpdate = g.addNode(QStringLiteral("core.event.update"), QPointF(0, 320));
	const quint64 nSeq = g.addNode(QStringLiteral("core.flow.sequence"), QPointF(240, 320));
	const quint64 nBranchActive = g.addNode(QStringLiteral("core.flow.branch"), QPointF(480, 260));
	const quint64 nGetActive = g.addNode(QStringLiteral("core.var.get"), QPointF(240, 420), {{QStringLiteral("variableId"), QStringLiteral("var_active")}});
	const quint64 nGetSpeed = g.addNode(QStringLiteral("core.var.get"), QPointF(240, 500), {{QStringLiteral("variableId"), QStringLiteral("var_speed")}});
	const quint64 nIfps = g.addNode(QStringLiteral("unigine.game.ifps"), QPointF(240, 580));
	const quint64 nMulStep = g.addNode(QStringLiteral("core.math.mul_float"), QPointF(460, 540));
	const quint64 nGetAxis = g.addNode(QStringLiteral("core.var.get"), QPointF(460, 640), {{QStringLiteral("variableId"), QStringLiteral("var_axis")}});
	const quint64 nScaleVec = g.addNode(QStringLiteral("core.vec3.scale"), QPointF(680, 580));
	const quint64 nTranslate = g.addNode(QStringLiteral("unigine.node.world_translate"), QPointF(760, 220));
	const quint64 nFlipFlop = g.addNode(QStringLiteral("core.flow.flip_flop"), QPointF(760, 360));
	const quint64 nLogFlipA = g.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(920, 360));
	if (auto *flipALog = g.findNode(nLogFlipA))
		flipALog->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("Idle Flip A"));
	const quint64 nLogTick = g.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(1120, 280));
	if (auto *tickLog = g.findNode(nLogTick))
		tickLog->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("Tick complete"));

	const quint64 nKeyR = g.addNode(QStringLiteral("unigine.input.is_key_pressed"), QPointF(240, 720));
	if (auto *keyNode = g.findNode(nKeyR))
		keyNode->pinDefaultValues.insert(QStringLiteral("key"), QStringLiteral("R"));
	const quint64 nBranchReset = g.addNode(QStringLiteral("core.flow.branch"), QPointF(480, 720));

	g.addWire(nUpdate, QStringLiteral("exec"), nSeq, QStringLiteral("exec"));
	g.addWire(nSeq, QStringLiteral("then_0"), nBranchActive, QStringLiteral("exec"));
	g.addWire(nSeq, QStringLiteral("then_1"), nBranchReset, QStringLiteral("exec"));

	g.addWire(nGetActive, QStringLiteral("value"), nBranchActive, QStringLiteral("condition"));
	g.addWire(nBranchActive, QStringLiteral("true"), nTranslate, QStringLiteral("exec"));
	g.addWire(nGetSpeed, QStringLiteral("value"), nMulStep, QStringLiteral("a"));
	g.addWire(nIfps, QStringLiteral("ifps"), nMulStep, QStringLiteral("b"));
	g.addWire(nGetAxis, QStringLiteral("value"), nScaleVec, QStringLiteral("vec"));
	g.addWire(nMulStep, QStringLiteral("result"), nScaleVec, QStringLiteral("scale"));
	g.addWire(nScaleVec, QStringLiteral("result"), nTranslate, QStringLiteral("delta"));

	g.addWire(nBranchActive, QStringLiteral("false"), nFlipFlop, QStringLiteral("exec"));
	g.addWire(nTranslate, QStringLiteral("exec"), nLogTick, QStringLiteral("exec"));
	g.addWire(nFlipFlop, QStringLiteral("a"), nLogFlipA, QStringLiteral("exec"));
	g.addWire(nLogFlipA, QStringLiteral("exec"), nLogTick, QStringLiteral("exec"));
	g.addWire(nFlipFlop, QStringLiteral("b"), nLogTick, QStringLiteral("exec"));

	g.addWire(nKeyR, QStringLiteral("pressed"), nBranchReset, QStringLiteral("condition"));
	g.addWire(nBranchReset, QStringLiteral("true"), nDoOnce, QStringLiteral("reset"));

	g.comments.push_back(CommentBox{1000, QStringLiteral("Movement & Reset"), QPointF(-20, -140), QSizeF(1200, 960), QStringLiteral("#2E3440")});
	return doc;
}

void testDocumentJsonRoundTrip()
{
	BlueprintDocument original = buildSampleBlueprintMover();
	original.outputDirectory = QStringLiteral("components/gameplay");
	const QJsonObject json = original.toJson();
	QString err;
	const auto parsed = BlueprintDocument::fromJson(json, &err);
	LG_CHECK(parsed.has_value());
	LG_CHECK(parsed->className == original.className);
	LG_CHECK(parsed->outputDirectory == QStringLiteral("components/gameplay"));
	LG_CHECK(parsed->variables.size() == original.variables.size());
	LG_CHECK(parsed->eventGraph().nodes.size() == original.eventGraph().nodes.size());
	LG_CHECK(parsed->eventGraph().wires.size() == original.eventGraph().wires.size());
	LG_CHECK(parsed->eventGraph().comments.size() == 1);
}

void testPureCycleDetection()
{
	const TypeRegistry types = TypeRegistry::createDefault();
	NodeCatalog catalog;
	registerCoreNodes(catalog);

	BlueprintDocument doc;
	doc.className = QStringLiteral("CycleTestComponent");
	FunctionGraph &g = doc.eventGraph();
	const quint64 nUpdate = g.addNode(QStringLiteral("core.event.update"));
	const quint64 nAdd1 = g.addNode(QStringLiteral("core.math.add_float"));
	const quint64 nAdd2 = g.addNode(QStringLiteral("core.math.add_float"));
	const quint64 nToStr = g.addNode(QStringLiteral("core.string.to_string"));
	const quint64 nLog = g.addNode(QStringLiteral("unigine.debug.log_message"));

	g.addWire(nUpdate, QStringLiteral("exec"), nLog, QStringLiteral("exec"));
	g.addWire(nAdd1, QStringLiteral("result"), nAdd2, QStringLiteral("a"));
	g.addWire(nAdd2, QStringLiteral("result"), nAdd1, QStringLiteral("a")); // cycle!
	g.addWire(nAdd2, QStringLiteral("result"), nToStr, QStringLiteral("value"));
	g.addWire(nToStr, QStringLiteral("result"), nLog, QStringLiteral("message"));

	const CSharpComponentBackend backend;
	const CompileResult res = backend.compile(doc, types, catalog);
	LG_CHECK(!res.ok);
	const bool hasCycleDiag = std::any_of(res.diagnostics.begin(), res.diagnostics.end(), [](const CompileDiagnostic &d) {
		return d.severity == DiagnosticSeverity::Error && d.message.contains(QStringLiteral("Cycle"), Qt::CaseInsensitive);
	});
	LG_CHECK(hasCycleDiag);
}

QString testEndToEndCompile()
{
	const TypeRegistry types = TypeRegistry::createDefault();
	NodeCatalog catalog;
	registerCoreNodes(catalog);

	const BlueprintDocument doc = buildSampleBlueprintMover();
	const CSharpComponentBackend backend;
	const CompileResult res = backend.compile(doc, types, catalog);

	if (!res.ok)
	{
		for (const CompileDiagnostic &d : res.diagnostics)
			std::cerr << "CompileDiagnostic: " << d.message.toStdString() << "\n";
	}
	LG_CHECK(res.ok);
	LG_CHECK(res.fileName == QStringLiteral("SampleBlueprintMover.cs"));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("public partial class SampleBlueprintMover : Component")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("[ShowInEditor]")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("private void Init()")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("private void Update()")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("WorldTranslate(")));
	// Diamond reconvergence: "Tick complete" must be emitted ONCE after if/else, not duplicated inside both branches
	LG_CHECK(res.generatedCode.count(QStringLiteral("Tick complete")) == 1);
	LG_CHECK(res.generatedCode.count(QStringLiteral("private bool _doOnce_")) == 1);
	LG_CHECK(res.generatedCode.contains(QStringLiteral("Idle Flip A")));

	return res.generatedCode;
}

QString testApiCatalogLoadAndCompile(const QString &catalogPath)
{
	QFile f(catalogPath);
	LG_CHECK(f.open(QIODevice::ReadOnly));
	QJsonParseError perr{};
	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &perr);
	LG_CHECK(perr.error == QJsonParseError::NoError && doc.isObject());

	TypeRegistry types = TypeRegistry::createDefault();
	NodeCatalog catalog;
	registerCoreNodes(catalog);

	QString err;
	LG_CHECK(types.loadFromJson(doc.object(), &err));
	LG_CHECK(catalog.loadFromJson(doc.object(), &err));
	LG_CHECK(catalog.allNodes().size() >= 150);
	LG_CHECK(types.isSubtypeOf(QStringLiteral("unigine.light_omni"), QStringLiteral("unigine.node")));
	LG_CHECK(types.isSubtypeOf(QStringLiteral("unigine.light_omni"), QStringLiteral("unigine.light")));

	BlueprintDocument bp;
	bp.className = QStringLiteral("SampleApiBlueprint");
	bp.variables = {
		{QStringLiteral("v_light"), QStringLiteral("spotLight"), QStringLiteral("unigine.light_omni"), QJsonValue(), true, QStringLiteral("Scene"), QString()},
		{QStringLiteral("v_body"), QStringLiteral("rigidBody"), QStringLiteral("unigine.body_rigid"), QJsonValue(), true, QStringLiteral("Physics"), QString()},
		{QStringLiteral("v_sound"), QStringLiteral("sfx"), QStringLiteral("unigine.sound_source"), QJsonValue(), true, QStringLiteral("Audio"), QString()}
	};

	FunctionGraph &g = bp.eventGraph();
	const quint64 nInit = g.addNode(QStringLiteral("core.event.init"));
	const quint64 nGetLight = g.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_light")}});
	const quint64 nSetIntensity = g.addNode(QStringLiteral("api.unigine.light.set_intensity"));
	if (auto *n = g.findNode(nSetIntensity))
		n->pinDefaultValues.insert(QStringLiteral("value"), 4.5);

	const quint64 nGetBody = g.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_body")}});
	const quint64 nAddImpulse = g.addNode(QStringLiteral("api.unigine.body_rigid.add_linear_impulse"));
	if (auto *n = g.findNode(nAddImpulse))
		n->pinDefaultValues.insert(QStringLiteral("impulse"), QJsonArray{0.0, 0.0, 12.0});

	const quint64 nGetSound = g.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_sound")}});
	const quint64 nPlaySound = g.addNode(QStringLiteral("api.unigine.sound_source.play"));

	// LightOmni -> Light subtype pin compatibility!
	g.addWire(nInit, QStringLiteral("exec"), nSetIntensity, QStringLiteral("exec"));
	g.addWire(nGetLight, QStringLiteral("value"), nSetIntensity, QStringLiteral("target"));
	g.addWire(nSetIntensity, QStringLiteral("exec"), nAddImpulse, QStringLiteral("exec"));
	g.addWire(nGetBody, QStringLiteral("value"), nAddImpulse, QStringLiteral("target"));
	g.addWire(nAddImpulse, QStringLiteral("exec"), nPlaySound, QStringLiteral("exec"));
	g.addWire(nGetSound, QStringLiteral("value"), nPlaySound, QStringLiteral("target"));

	const CSharpComponentBackend backend;
	const CompileResult res = backend.compile(bp, types, catalog);
	if (!res.ok)
	{
		for (const CompileDiagnostic &d : res.diagnostics)
			std::cerr << "API CompileDiagnostic: " << d.message.toStdString() << "\n";
	}
	LG_CHECK(res.ok);
	LG_CHECK(res.generatedCode.contains(QStringLiteral("public Unigine.LightOmni spotLight = null;")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("(spotLight).Intensity = 4.5f;")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("(rigidBody).AddLinearImpulse(new vec3(0.0f, 0.0f, 12.0f));")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("(sfx).Play();")));
	return res.generatedCode;
}

QString testUserFunctionsAndCalls()
{
	const TypeRegistry types = TypeRegistry::createDefault();
	NodeCatalog catalog;
	registerCoreNodes(catalog);

	BlueprintDocument doc;
	doc.className = QStringLiteral("SampleFunctionsBlueprint");
	doc.variables = {
		{QStringLiteral("var_step"), QStringLiteral("stepSize"), QStringLiteral("core.float"), 2.5, true, QStringLiteral("Move"), QString()}
	};

	// 1. Pure single-output function: ComputeScaled(speed: float, axis: Vec3) -> (delta: Vec3)
	FunctionGraph pureFn;
	pureFn.id = QStringLiteral("fn_compute");
	pureFn.name = QStringLiteral("ComputeScaled");
	pureFn.isEventGraph = false;
	pureFn.isPure = true;
	pureFn.accessModifier = QStringLiteral("private");
	pureFn.inputs = {
		{QStringLiteral("in_speed"), QStringLiteral("moveSpeed"), QStringLiteral("core.float"), 1.0},
		{QStringLiteral("in_axis"), QStringLiteral("axis"), QStringLiteral("unigine.vec3"), QJsonArray{0.0, 1.0, 0.0}}
	};
	pureFn.outputs = {
		{QStringLiteral("out_delta"), QStringLiteral("delta"), QStringLiteral("unigine.vec3"), QJsonValue()}
	};
	const quint64 pEntry = pureFn.addNode(QStringLiteral("core.func.entry"));
	const quint64 pScale = pureFn.addNode(QStringLiteral("core.vec3.scale"));
	const quint64 pRet = pureFn.addNode(QStringLiteral("core.func.return"));
	pureFn.addWire(pEntry, QStringLiteral("in_axis"), pScale, QStringLiteral("vec"));
	pureFn.addWire(pEntry, QStringLiteral("in_speed"), pScale, QStringLiteral("scale"));
	pureFn.addWire(pScale, QStringLiteral("result"), pRet, QStringLiteral("out_delta"));

	// 2. Impure multi-output function (uses C# out params): SplitAndLog(val: int) -> (doubled: int, label: string)
	FunctionGraph impureFn;
	impureFn.id = QStringLiteral("fn_split");
	impureFn.name = QStringLiteral("SplitAndLog");
	impureFn.isEventGraph = false;
	impureFn.isPure = false;
	impureFn.accessModifier = QStringLiteral("public");
	impureFn.inputs = {
		{QStringLiteral("in_val"), QStringLiteral("val"), QStringLiteral("core.int"), 3}
	};
	impureFn.outputs = {
		{QStringLiteral("out_dbl"), QStringLiteral("doubled"), QStringLiteral("core.int"), 0},
		{QStringLiteral("out_lbl"), QStringLiteral("label"), QStringLiteral("core.string"), QString()}
	};
	const quint64 iEntry = impureFn.addNode(QStringLiteral("core.func.entry"));
	const quint64 iMul = impureFn.addNode(QStringLiteral("core.math.mul_int"));
	if (auto *mul = impureFn.findNode(iMul))
		mul->pinDefaultValues.insert(QStringLiteral("b"), 2);
	const quint64 iConcat = impureFn.addNode(QStringLiteral("core.string.concat"));
	if (auto *cat = impureFn.findNode(iConcat))
	{
		cat->pinDefaultValues.insert(QStringLiteral("a"), QStringLiteral("Val="));
		cat->pinDefaultValues.insert(QStringLiteral("separator"), QStringLiteral(""));
	}
	const quint64 iLog = impureFn.addNode(QStringLiteral("unigine.debug.log_message"));
	const quint64 iRet = impureFn.addNode(QStringLiteral("core.func.return"));
	impureFn.addWire(iEntry, QStringLiteral("exec"), iLog, QStringLiteral("exec"));
	impureFn.addWire(iEntry, QStringLiteral("in_val"), iMul, QStringLiteral("a"));
	impureFn.addWire(iEntry, QStringLiteral("in_val"), iConcat, QStringLiteral("b"));
	impureFn.addWire(iConcat, QStringLiteral("result"), iLog, QStringLiteral("message"));
	impureFn.addWire(iLog, QStringLiteral("exec"), iRet, QStringLiteral("exec"));
	impureFn.addWire(iMul, QStringLiteral("result"), iRet, QStringLiteral("out_dbl"));
	impureFn.addWire(iConcat, QStringLiteral("result"), iRet, QStringLiteral("out_lbl"));

	doc.graphs.push_back(std::move(pureFn));
	doc.graphs.push_back(std::move(impureFn));

	// EventGraph calls both functions
	FunctionGraph &eg = doc.eventGraph();
	const quint64 nUpdate = eg.addNode(QStringLiteral("core.event.update"));
	const quint64 nGetStep = eg.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("var_step")}});
	const quint64 nCallPure = eg.addNode(QStringLiteral("core.func.call"), {}, {{QStringLiteral("graphId"), QStringLiteral("fn_compute")}});
	const quint64 nCallImpure = eg.addNode(QStringLiteral("core.func.call"), {}, {{QStringLiteral("graphId"), QStringLiteral("fn_split")}});
	if (auto *ci = eg.findNode(nCallImpure))
		ci->pinDefaultValues.insert(QStringLiteral("in_val"), 7);
	const quint64 nTranslate = eg.addNode(QStringLiteral("unigine.node.world_translate"));
	const quint64 nLogOut = eg.addNode(QStringLiteral("unigine.debug.log_message"));

	eg.addWire(nUpdate, QStringLiteral("exec"), nCallImpure, QStringLiteral("exec"));
	eg.addWire(nCallImpure, QStringLiteral("exec"), nTranslate, QStringLiteral("exec"));
	eg.addWire(nGetStep, QStringLiteral("value"), nCallPure, QStringLiteral("in_speed"));
	eg.addWire(nCallPure, QStringLiteral("out_delta"), nTranslate, QStringLiteral("delta"));
	eg.addWire(nTranslate, QStringLiteral("exec"), nLogOut, QStringLiteral("exec"));
	eg.addWire(nCallImpure, QStringLiteral("out_lbl"), nLogOut, QStringLiteral("message"));

	// Round-trip multi-graph JSON
	QString parseErr;
	const auto roundTrip = BlueprintDocument::fromJson(doc.toJson(), &parseErr);
	LG_CHECK(roundTrip.has_value());
	LG_CHECK(roundTrip->graphs.size() == 3);
	LG_CHECK(roundTrip->findGraph(QStringLiteral("fn_compute"))->isPure);
	LG_CHECK(roundTrip->findGraph(QStringLiteral("fn_split"))->outputs.size() == 2);

	const CSharpComponentBackend backend;
	const CompileResult res = backend.compile(*roundTrip, types, catalog);
	if (!res.ok)
	{
		for (const CompileDiagnostic &d : res.diagnostics)
			std::cerr << "Function CompileDiagnostic: " << d.message.toStdString() << "\n";
	}
	LG_CHECK(res.ok);
	LG_CHECK(res.generatedCode.contains(QStringLiteral("private Vec3 ComputeScaled(float moveSpeed, Vec3 axis)")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("public void SplitAndLog(int val, out int doubled, out string label)")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("SplitAndLog(7, out int ")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("ComputeScaled(stepSize, ")));
	return res.generatedCode;
}

void testRerouteAndCommentBoxes()
{
	const TypeRegistry types = TypeRegistry::createDefault();
	NodeCatalog catalog;
	registerCoreNodes(catalog);

	BlueprintDocument doc;
	doc.className = QStringLiteral("RerouteCommentComponent");
	doc.variables = {
		{QStringLiteral("v_val"), QStringLiteral("myVal"), QStringLiteral("core.float"), 4.25, true, QStringLiteral("Data"), QString()}
	};

	FunctionGraph &g = doc.eventGraph();
	const quint64 nInit = g.addNode(QStringLiteral("core.event.init"));
	const quint64 nExecReroute = g.addNode(QStringLiteral("core.reroute.exec"));
	const quint64 nLog = g.addNode(QStringLiteral("unigine.debug.log_message"));
	const quint64 nGet = g.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_val")}});
	const quint64 nDataReroute = g.addNode(QStringLiteral("core.reroute.data"), {}, {{QStringLiteral("typeId"), QStringLiteral("core.float")}});

	g.addWire(nInit, QStringLiteral("exec"), nExecReroute, QStringLiteral("exec"));
	g.addWire(nExecReroute, QStringLiteral("exec"), nLog, QStringLiteral("exec"));
	g.addWire(nGet, QStringLiteral("value"), nDataReroute, QStringLiteral("in"));
	g.addWire(nDataReroute, QStringLiteral("out"), nLog, QStringLiteral("message"));
	g.comments.push_back(CommentBox{101, QStringLiteral("Init Chain"), QPointF(-40, -60), QSizeF(520, 240), QStringLiteral("#2D6B58")});

	// Check dynamic pin resolution on data reroute
	const auto rerouteOutPins = doc.resolveNodePins(*g.findNode(nDataReroute), catalog, &g);
	LG_CHECK(rerouteOutPins.size() == 2);
	LG_CHECK(rerouteOutPins[0].typeId == QStringLiteral("core.float"));
	LG_CHECK(rerouteOutPins[1].typeId == QStringLiteral("core.float"));

	QString parseErr;
	const auto parsed = BlueprintDocument::fromJson(doc.toJson(), &parseErr);
	LG_CHECK(parsed.has_value());
	LG_CHECK(parsed->eventGraph().comments.size() == 1);
	LG_CHECK(parsed->eventGraph().comments[0].title == QStringLiteral("Init Chain"));

	const CSharpComponentBackend backend;
	const CompileResult res = backend.compile(*parsed, types, catalog);
	LG_CHECK(res.ok);
	// Zero extra locals emitted for data reroute passthrough
	LG_CHECK(!res.generatedCode.contains(QStringLiteral("_n%1").arg(nDataReroute)));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("Log.MessageLine((myVal).ToString(System.Globalization.CultureInfo.InvariantCulture));")));
}

QString testProjectApiCatalogAndCompile(const QString &projectCatalogPath)
{
	QFile f(projectCatalogPath);
	LG_CHECK(f.open(QIODevice::ReadOnly));
	QJsonParseError perr{};
	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &perr);
	LG_CHECK(perr.error == QJsonParseError::NoError && doc.isObject());

	TypeRegistry types = TypeRegistry::createDefault();
	NodeCatalog catalog;
	registerCoreNodes(catalog);

	QString err;
	LG_CHECK(types.loadFromJson(doc.object(), &err));
	LG_CHECK(catalog.loadFromJson(doc.object(), &err));
	LG_CHECK(types.findType(QStringLiteral("project.sample_blueprint_mover")) != nullptr);
	LG_CHECK(catalog.findNode(QStringLiteral("api.project.sample_blueprint_mover.get_component")) != nullptr);
	LG_CHECK(catalog.findNode(QStringLiteral("api.project.sample_blueprint_mover.set_speed")) != nullptr);

	BlueprintDocument bp;
	bp.className = QStringLiteral("SampleProjectApiBlueprint");
	FunctionGraph &g = bp.eventGraph();
	const quint64 nInit = g.addNode(QStringLiteral("core.event.init"));
	const quint64 nGetMover = g.addNode(QStringLiteral("api.project.sample_blueprint_mover.get_component"));
	const quint64 nSetSpeed = g.addNode(QStringLiteral("api.project.sample_blueprint_mover.set_speed"));
	if (auto *s = g.findNode(nSetSpeed))
		s->pinDefaultValues.insert(QStringLiteral("value"), 8.5);
	const quint64 nGetActive = g.addNode(QStringLiteral("api.project.sample_blueprint_mover.get_is_active"));
	const quint64 nBranch = g.addNode(QStringLiteral("core.flow.branch"));
	const quint64 nLog = g.addNode(QStringLiteral("unigine.debug.log_message"));
	if (auto *l = g.findNode(nLog))
		l->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("Mover active"));

	g.addWire(nInit, QStringLiteral("exec"), nSetSpeed, QStringLiteral("exec"));
	g.addWire(nGetMover, QStringLiteral("component"), nSetSpeed, QStringLiteral("target"));
	g.addWire(nGetMover, QStringLiteral("component"), nGetActive, QStringLiteral("target"));
	g.addWire(nSetSpeed, QStringLiteral("exec"), nBranch, QStringLiteral("exec"));
	g.addWire(nGetActive, QStringLiteral("value"), nBranch, QStringLiteral("condition"));
	g.addWire(nBranch, QStringLiteral("true"), nLog, QStringLiteral("exec"));

	const CSharpComponentBackend backend;
	const CompileResult res = backend.compile(bp, types, catalog);
	if (!res.ok)
	{
		for (const CompileDiagnostic &d : res.diagnostics)
			std::cerr << "Project API CompileDiagnostic: " << d.message.toStdString() << "\n";
	}
	LG_CHECK(res.ok);
	LG_CHECK(res.generatedCode.contains(QStringLiteral("ComponentSystem.GetComponent<SampleBlueprintMover>(node)")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral(".speed = 8.5f;")));
	return res.generatedCode;
}

void testLegacyV1Migration()
{
	const TypeRegistry types = TypeRegistry::createDefault();
	NodeCatalog catalog;
	registerCoreNodes(catalog);

	const QJsonObject v1 = QJsonDocument::fromJson(R"json({
		"nodes": [
			{ "id": 0, "position": {"x": -400, "y": -100}, "internal-data": {"model-name": "Float Constant", "value": 12.5} },
			{ "id": 1, "position": {"x": -400, "y": 40}, "internal-data": {"model-name": "Float Constant", "value": 5.0} },
			{ "id": 2, "position": {"x": -160, "y": -80}, "internal-data": {"model-name": "Add"} },
			{ "id": 3, "position": {"x": -160, "y": 40}, "internal-data": {"model-name": "Compare Float", "op": 4} },
			{ "id": 4, "position": {"x": 100, "y": -20}, "internal-data": {"model-name": "Branch (Select Float)"} },
			{ "id": 5, "position": {"x": -160, "y": -220}, "internal-data": {"model-name": "Event / Method", "method_name": "Init"} },
			{ "id": 6, "position": {"x": 360, "y": -120}, "internal-data": {"model-name": "Display Float"} }
		],
		"connections": [
			{ "outNodeId": 0, "outPortIndex": 0, "inNodeId": 2, "inPortIndex": 0 },
			{ "outNodeId": 1, "outPortIndex": 0, "inNodeId": 2, "inPortIndex": 1 },
			{ "outNodeId": 0, "outPortIndex": 0, "inNodeId": 3, "inPortIndex": 0 },
			{ "outNodeId": 1, "outPortIndex": 0, "inNodeId": 3, "inPortIndex": 1 },
			{ "outNodeId": 3, "outPortIndex": 0, "inNodeId": 4, "inPortIndex": 0 },
			{ "outNodeId": 2, "outPortIndex": 0, "inNodeId": 4, "inPortIndex": 1 },
			{ "outNodeId": 1, "outPortIndex": 0, "inNodeId": 4, "inPortIndex": 2 },
			{ "outNodeId": 5, "outPortIndex": 0, "inNodeId": 6, "inPortIndex": 0 }
		]
	})json").object();

	QString summary;
	const auto docOpt = BlueprintDocument::fromLegacyV1Json(v1, catalog, QStringLiteral("LegacyMathV1"), &summary);
	LG_CHECK(docOpt.has_value());
	LG_CHECK(docOpt->className == QStringLiteral("LegacyMathV1"));
	LG_CHECK(docOpt->variables.size() == 2);
	LG_CHECK(docOpt->eventGraph().nodes.size() == 7);
	LG_CHECK(docOpt->eventGraph().wires.size() == 8);
	LG_CHECK(!summary.isEmpty());

	const CSharpComponentBackend backend;
	const CompileResult res = backend.compile(*docOpt, types, catalog);
	LG_CHECK(res.ok);
	LG_CHECK(res.generatedCode.contains(QStringLiteral("public partial class LegacyMathV1 : Component")));
}

QString testPhase3BFlowTimersAndEvents()
{
	TypeRegistry types = TypeRegistry::createDefault();
	const TypeDescriptor *keyTd = types.findType(QStringLiteral("unigine.input_key"));
	LG_CHECK(keyTd != nullptr);
	LG_CHECK(keyTd->enumValues.contains(QStringLiteral("SPACE")));
	LG_CHECK(keyTd->enumValues.contains(QStringLiteral("W")));

	// Verify enumValues survive saveToJson -> loadFromJson round-trip
	TypeRegistry reloadedTypes;
	QString err;
	LG_CHECK(reloadedTypes.loadFromJson(types.saveToJson(), &err));
	const TypeDescriptor *reloadedKeyTd = reloadedTypes.findType(QStringLiteral("unigine.input_key"));
	LG_CHECK(reloadedKeyTd != nullptr && reloadedKeyTd->enumValues.contains(QStringLiteral("SPACE")));

	NodeCatalog catalog;
	registerCoreNodes(catalog);

	BlueprintDocument doc;
	doc.className = QStringLiteral("Phase3BVerifyComponent");
	doc.variables = {
		{QStringLiteral("v_state"), QStringLiteral("stateInt"), QStringLiteral("core.int"), 10, true, QStringLiteral("State"), QString()},
		{QStringLiteral("v_mode"), QStringLiteral("modeStr"), QStringLiteral("core.string"), QStringLiteral("start"), true, QStringLiteral("State"), QString()},
		{QStringLiteral("v_key"), QStringLiteral("activeKey"), QStringLiteral("unigine.input_key"), QStringLiteral("W"), true, QStringLiteral("Input"), QString()},
		{QStringLiteral("v_flag"), QStringLiteral("runDelayed"), QStringLiteral("core.bool"), true, true, QStringLiteral("Flow"), QString()}
	};
	doc.eventDispatchers = {
		EventDispatcherDecl{
			QStringLiteral("disp_hit"),
			QStringLiteral("OnPhaseEvent"),
			{
				FunctionParam{QStringLiteral("p_amt"), QStringLiteral("amount"), QStringLiteral("core.int"), 1},
				FunctionParam{QStringLiteral("p_lbl"), QStringLiteral("label"), QStringLiteral("core.string"), QStringLiteral("ok")}
			}
		}
	};

	FunctionGraph &g = doc.eventGraph();
	const quint64 nInit = g.addNode(QStringLiteral("core.event.init"));
	const quint64 nSeq = g.addNode(QStringLiteral("core.flow.sequence"), {}, {{QStringLiteral("pinCount"), 3}});
	LG_CHECK(doc.resolveNodePins(*g.findNode(nSeq), catalog, &g).size() == 4); // 1 exec in + 3 exec out

	// Branch 0: Switch on Int (10, 20) -> common merge node
	const quint64 nGetInt = g.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_state")}});
	const quint64 nSwInt = g.addNode(QStringLiteral("core.flow.switch_int"), {}, {{QStringLiteral("cases"), QJsonArray{10, 20}}});
	const quint64 nLogSw10 = g.addNode(QStringLiteral("unigine.debug.log_message"));
	if (auto *n = g.findNode(nLogSw10))
		n->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("Case10"));
	const quint64 nLogSw20 = g.addNode(QStringLiteral("unigine.debug.log_message"));
	if (auto *n = g.findNode(nLogSw20))
		n->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("Case20"));
	const quint64 nLogSwDef = g.addNode(QStringLiteral("unigine.debug.log_message"));
	if (auto *n = g.findNode(nLogSwDef))
		n->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("CaseDef"));
	const quint64 nLogSwMerge = g.addNode(QStringLiteral("unigine.debug.log_message"));
	if (auto *n = g.findNode(nLogSwMerge))
		n->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("AfterSwitchInt"));

	// Branch 1: Switch on String (case-insensitive) -> Switch on Enum -> Bind Dispatcher -> Call Dispatcher
	const quint64 nGetStr = g.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_mode")}});
	const quint64 nSwStr = g.addNode(QStringLiteral("core.flow.switch_string"), {}, {
		{QStringLiteral("cases"), QJsonArray{QStringLiteral("Start"), QStringLiteral("Stop")}},
		{QStringLiteral("caseSensitive"), false}
	});
	const quint64 nGetKey = g.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_key")}});
	const quint64 nSwEnum = g.addNode(QStringLiteral("core.flow.switch_enum"), {}, {
		{QStringLiteral("enumTypeId"), QStringLiteral("unigine.input_key")},
		{QStringLiteral("cases"), QJsonArray{QStringLiteral("W"), QStringLiteral("SPACE")}}
	});
	const quint64 nBindDisp = g.addNode(QStringLiteral("core.event.bind_dispatcher"), {}, {{QStringLiteral("dispatcherId"), QStringLiteral("disp_hit")}});
	const quint64 nLogDisp = g.addNode(QStringLiteral("unigine.debug.log_message"));
	const quint64 nCallDisp = g.addNode(QStringLiteral("core.event.call_dispatcher"), {}, {{QStringLiteral("dispatcherId"), QStringLiteral("disp_hit")}});
	if (auto *n = g.findNode(nCallDisp))
	{
		n->pinDefaultValues.insert(QStringLiteral("p_amt"), 42);
		n->pinDefaultValues.insert(QStringLiteral("p_lbl"), QStringLiteral("Ping"));
	}

	// Branch 2: Branch -> True: Delay(0.25) -> SyncAfterDelayLog (should NOT sync-merge with False because Delay is latent!), False -> LogAfterBranch -> SendEventToNode -> Unbind
	const quint64 nGetFlag = g.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_flag")}});
	const quint64 nBranch = g.addNode(QStringLiteral("core.flow.branch"));
	const quint64 nDelay = g.addNode(QStringLiteral("core.time.delay"));
	if (auto *n = g.findNode(nDelay))
		n->pinDefaultValues.insert(QStringLiteral("duration"), 0.25);
	const quint64 nRetrig = g.addNode(QStringLiteral("core.time.retriggerable_delay"));
	const quint64 nAfterShared = g.addNode(QStringLiteral("unigine.debug.log_message"));
	if (auto *n = g.findNode(nAfterShared))
		n->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("BranchOrDelayedEnd"));

	const quint64 nSetTimer = g.addNode(QStringLiteral("core.time.set_timer"));
	if (auto *n = g.findNode(nSetTimer))
	{
		n->pinDefaultValues.insert(QStringLiteral("name"), QStringLiteral("Heartbeat"));
		n->pinDefaultValues.insert(QStringLiteral("interval"), 0.5);
		n->pinDefaultValues.insert(QStringLiteral("looping"), true);
	}
	const quint64 nLogTick = g.addNode(QStringLiteral("unigine.debug.log_message"));
	if (auto *n = g.findNode(nLogTick))
		n->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("TimerTick"));
	const quint64 nIsTimer = g.addNode(QStringLiteral("core.time.is_timer_active"));
	if (auto *n = g.findNode(nIsTimer))
		n->pinDefaultValues.insert(QStringLiteral("name"), QStringLiteral("Heartbeat"));
	const quint64 nLogActive = g.addNode(QStringLiteral("unigine.debug.log_message"));
	const quint64 nClearTimer = g.addNode(QStringLiteral("core.time.clear_timer"));
	if (auto *n = g.findNode(nClearTimer))
		n->pinDefaultValues.insert(QStringLiteral("name"), QStringLiteral("Heartbeat"));
	const quint64 nSendNode = g.addNode(QStringLiteral("core.event.send_to_node"));
	if (auto *n = g.findNode(nSendNode))
		n->pinDefaultValues.insert(QStringLiteral("eventName"), QStringLiteral("OnRemotePing"));

	// Public custom event entry
	const quint64 nCustomEv = g.addNode(QStringLiteral("core.event.custom"), {}, {
		{QStringLiteral("methodName"), QStringLiteral("OnRemotePing")},
		{QStringLiteral("accessModifier"), QStringLiteral("public")}
	});
	const quint64 nLogPing = g.addNode(QStringLiteral("unigine.debug.log_message"));
	if (auto *n = g.findNode(nLogPing))
		n->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("RemotePingReceived"));

	g.addWire(nInit, QStringLiteral("exec"), nSeq, QStringLiteral("exec"));
	g.addWire(nSeq, QStringLiteral("then_0"), nSwInt, QStringLiteral("exec"));
	g.addWire(nGetInt, QStringLiteral("value"), nSwInt, QStringLiteral("selection"));
	g.addWire(nSwInt, QStringLiteral("case_0"), nLogSw10, QStringLiteral("exec"));
	g.addWire(nSwInt, QStringLiteral("case_1"), nLogSw20, QStringLiteral("exec"));
	g.addWire(nSwInt, QStringLiteral("default"), nLogSwDef, QStringLiteral("exec"));
	g.addWire(nLogSw10, QStringLiteral("exec"), nLogSwMerge, QStringLiteral("exec"));
	g.addWire(nLogSw20, QStringLiteral("exec"), nLogSwMerge, QStringLiteral("exec"));
	g.addWire(nLogSwDef, QStringLiteral("exec"), nLogSwMerge, QStringLiteral("exec"));

	g.addWire(nSeq, QStringLiteral("then_1"), nSwStr, QStringLiteral("exec"));
	g.addWire(nGetStr, QStringLiteral("value"), nSwStr, QStringLiteral("selection"));
	g.addWire(nSwStr, QStringLiteral("case_0"), nSwEnum, QStringLiteral("exec"));
	g.addWire(nGetKey, QStringLiteral("value"), nSwEnum, QStringLiteral("selection"));
	g.addWire(nSwEnum, QStringLiteral("case_0"), nBindDisp, QStringLiteral("exec"));
	g.addWire(nBindDisp, QStringLiteral("on_event"), nLogDisp, QStringLiteral("exec"));
	g.addWire(nBindDisp, QStringLiteral("p_lbl"), nLogDisp, QStringLiteral("message"));
	g.addWire(nBindDisp, QStringLiteral("exec"), nCallDisp, QStringLiteral("exec"));

	g.addWire(nSeq, QStringLiteral("then_2"), nBranch, QStringLiteral("exec"));
	g.addWire(nGetFlag, QStringLiteral("value"), nBranch, QStringLiteral("condition"));
	g.addWire(nBranch, QStringLiteral("true"), nDelay, QStringLiteral("exec"));
	g.addWire(nDelay, QStringLiteral("completed"), nRetrig, QStringLiteral("exec"));
	g.addWire(nRetrig, QStringLiteral("completed"), nAfterShared, QStringLiteral("exec"));
	g.addWire(nBranch, QStringLiteral("false"), nSetTimer, QStringLiteral("exec"));
	g.addWire(nSetTimer, QStringLiteral("on_tick"), nLogTick, QStringLiteral("exec"));
	g.addWire(nSetTimer, QStringLiteral("exec"), nLogActive, QStringLiteral("exec"));
	g.addWire(nIsTimer, QStringLiteral("active"), nLogActive, QStringLiteral("message"));
	g.addWire(nLogActive, QStringLiteral("exec"), nClearTimer, QStringLiteral("exec"));
	g.addWire(nClearTimer, QStringLiteral("exec"), nSendNode, QStringLiteral("exec"));
	g.addWire(nSendNode, QStringLiteral("exec"), nAfterShared, QStringLiteral("exec"));
	g.addWire(nCustomEv, QStringLiteral("exec"), nLogPing, QStringLiteral("exec"));
	g.addWire(nLogPing, QStringLiteral("exec"), nBindDisp, QStringLiteral("unbind"));

	// Round-trip document with eventDispatchers
	const auto parsed = BlueprintDocument::fromJson(doc.toJson(), &err);
	LG_CHECK(parsed.has_value());
	LG_CHECK(parsed->eventDispatchers.size() == 1);
	LG_CHECK(parsed->eventDispatchers[0].params.size() == 2);

	const CSharpComponentBackend backend;
	const CompileResult res = backend.compile(*parsed, types, catalog);
	if (!res.ok)
	{
		for (const CompileDiagnostic &d : res.diagnostics)
			std::cerr << "Phase3B CompileDiagnostic: " << d.message.toStdString() << "\n";
	}
	LG_CHECK(res.ok);
	LG_CHECK(res.generatedCode.contains(QStringLiteral("public event Action<int, string> OnPhaseEvent;")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("switch (stateInt)")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("ToLowerInvariant()")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("case Input.KEY.W:")));
	LG_CHECK(res.generatedCode.count(QStringLiteral("AfterSwitchInt")) == 1);
	LG_CHECK(res.generatedCode.contains(QStringLiteral("private void Update()")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("_TickTimers();")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("private void Shutdown()")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("_UnbindAllEvents();")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("public void OnRemotePing()")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("_SendNodeEvent(")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("OnPhaseEvent?.Invoke(42, \"Ping\")")));
	LG_CHECK(res.generatedCode.count(QStringLiteral("BranchOrDelayedEnd")) == 2);
	LG_CHECK(res.generatedCode.contains(QStringLiteral("OnPhaseEvent -= _evHandler_")));

	// Verify external declarative event_bind node + injecting into user-defined Update()/Shutdown()
	NodeCatalog extCatalog = catalog;
	const QJsonObject extPatch = QJsonDocument::fromJson(R"json({
		"nodes": [
			{
				"id": "ext.test.bind_ping",
				"title": "Bind External Ping",
				"category": "Test",
				"headerColorHex": "#8C3E3E",
				"isPure": false,
				"pins": [
					{"id": "exec", "displayName": "Bind", "direction": "in", "kind": "exec", "typeId": "core.exec"},
					{"id": "unbind", "displayName": "Unbind", "direction": "in", "kind": "exec", "typeId": "core.exec"},
					{"id": "target", "displayName": "Target", "direction": "in", "kind": "data", "typeId": "unigine.component"},
					{"id": "exec", "displayName": "Exec", "direction": "out", "kind": "exec", "typeId": "core.exec"},
					{"id": "on_event", "displayName": "On Event", "direction": "out", "kind": "exec", "typeId": "core.exec"},
					{"id": "arg0", "displayName": "Value", "direction": "out", "kind": "data", "typeId": "core.float"}
				],
				"binding": {"kind": "event_bind", "templateText": "OnExternalPing"}
			}
		]
	})json").object();
	LG_CHECK(extCatalog.loadFromJson(extPatch, &err));

	BlueprintDocument injDoc;
	injDoc.className = QStringLiteral("Phase3BInjectedComponent");
	FunctionGraph &ig = injDoc.eventGraph();
	const quint64 iInit = ig.addNode(QStringLiteral("core.event.init"));
	const quint64 iUpd = ig.addNode(QStringLiteral("core.event.update"));
	const quint64 iSd = ig.addNode(QStringLiteral("core.event.shutdown"));
	const quint64 iDelay = ig.addNode(QStringLiteral("core.time.delay"));
	const quint64 iBind = ig.addNode(QStringLiteral("ext.test.bind_ping"));
	const quint64 iLogVal = ig.addNode(QStringLiteral("unigine.debug.log_message"));
	ig.addWire(iInit, QStringLiteral("exec"), iBind, QStringLiteral("exec"));
	ig.addWire(iBind, QStringLiteral("exec"), iDelay, QStringLiteral("exec"));
	ig.addWire(iBind, QStringLiteral("on_event"), iLogVal, QStringLiteral("exec"));
	ig.addWire(iBind, QStringLiteral("arg0"), iLogVal, QStringLiteral("message"));
	Q_UNUSED(iUpd);
	Q_UNUSED(iSd);

	const CompileResult injRes = backend.compile(injDoc, types, extCatalog);
	LG_CHECK(injRes.ok);
	LG_CHECK(injRes.generatedCode.count(QStringLiteral("private void Update()")) == 1);
	LG_CHECK(injRes.generatedCode.count(QStringLiteral("private void Shutdown()")) == 1);
	LG_CHECK(injRes.generatedCode.contains(QStringLiteral("_TickTimers();")));
	LG_CHECK(injRes.generatedCode.contains(QStringLiteral("_UnbindAllEvents();")));
	LG_CHECK(injRes.generatedCode.contains(QStringLiteral(".OnExternalPing += ")));

	// Negative test: value Return inside Delay callback must emit an error diagnostic
	BlueprintDocument badDoc;
	badDoc.className = QStringLiteral("BadCallbackReturn");
	FunctionGraph badFn;
	badFn.id = QStringLiteral("fn_bad");
	badFn.name = QStringLiteral("TryDelayedReturn");
	badFn.isEventGraph = false;
	badFn.isPure = false;
	badFn.outputs = {FunctionParam{QStringLiteral("out_v"), QStringLiteral("val"), QStringLiteral("core.int"), 0}};
	const quint64 bEntry = badFn.addNode(QStringLiteral("core.func.entry"));
	const quint64 bDelay = badFn.addNode(QStringLiteral("core.time.delay"));
	const quint64 bRet = badFn.addNode(QStringLiteral("core.func.return"));
	badFn.addWire(bEntry, QStringLiteral("exec"), bDelay, QStringLiteral("exec"));
	badFn.addWire(bDelay, QStringLiteral("completed"), bRet, QStringLiteral("exec"));
	badDoc.graphs.push_back(std::move(badFn));

	const CompileResult badRes = backend.compile(badDoc, types, catalog);
	LG_CHECK(!badRes.ok);
	const bool hasCbReturnErr = std::any_of(badRes.diagnostics.begin(), badRes.diagnostics.end(), [](const CompileDiagnostic &d) {
		return d.severity == DiagnosticSeverity::Error && d.message.contains(QStringLiteral("callback"), Qt::CaseInsensitive);
	});
	LG_CHECK(hasCbReturnErr);

	return res.generatedCode;
}

void testPhase3CClipboardAndSnapshots()
{
	TypeRegistry types = TypeRegistry::createDefault();
	NodeCatalog catalog;
	registerCoreNodes(catalog);

	BlueprintDocument doc;
	doc.className = QStringLiteral("ClipboardTestComponent");
	doc.variables = {
		{QStringLiteral("v_hp"), QStringLiteral("health"), QStringLiteral("core.float"), 100.0, true, QString(), QString()}
	};

	FunctionGraph fn;
	fn.id = QStringLiteral("func_sub");
	fn.name = QStringLiteral("SubRoutine");
	fn.isEventGraph = false;
	const quint64 fnEntry = fn.addNode(QStringLiteral("core.func.entry"), QPointF(-300.0, 0.0));
	const quint64 fnSeq = fn.addNode(QStringLiteral("core.flow.sequence"), QPointF(-100.0, 0.0), {{QStringLiteral("pinCount"), 3}});
	const quint64 fnLog = fn.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(160.0, 0.0));
	if (auto *logNode = fn.findNode(fnLog))
		logNode->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("CopiedSeqLog"));
	const quint64 fnUnselected = fn.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(420.0, 0.0));
	const quint64 fnRet = fn.addNode(QStringLiteral("core.func.return"), QPointF(420.0, 140.0));

	fn.addWire(fnEntry, QStringLiteral("exec"), fnSeq, QStringLiteral("exec"));
	fn.addWire(fnSeq, QStringLiteral("then_2"), fnLog, QStringLiteral("exec"));
	fn.addWire(fnLog, QStringLiteral("exec"), fnUnselected, QStringLiteral("exec"));
	fn.comments.push_back(CommentBox{
		fn.allocateId(),
		QStringLiteral("Cluster Comment"),
		QPointF(-130.0, -50.0),
		QSizeF(360.0, 180.0),
		QStringLiteral("#47809D")
	});
	const quint64 copiedCommentId = fn.comments.back().id;

	// 1. Serialize selection: must skip core.func.entry, include internal wire by string pinId & comment, exclude wires to unselected nodes
	const auto payloadOpt = serializeClipboardSelection(fn, {fnEntry, fnSeq, fnLog}, {copiedCommentId});
	LG_CHECK(payloadOpt.has_value());
	LG_CHECK(payloadOpt->nodes.size() == 2);
	LG_CHECK(payloadOpt->wires.size() == 1);
	LG_CHECK(payloadOpt->wires[0].fromPinId == QStringLiteral("then_2"));
	LG_CHECK(payloadOpt->wires[0].toPinId == QStringLiteral("exec"));
	LG_CHECK(payloadOpt->comments.size() == 1);

	// 2. Round-trip bytes & reject foreign content
	const QByteArray bytes = clipboardPayloadToBytes(*payloadOpt);
	const auto parsedOpt = parseClipboardJson(bytes);
	LG_CHECK(parsedOpt.has_value());
	LG_CHECK(parsedOpt->nodes.size() == 2);
	LG_CHECK(parsedOpt->wires.size() == 1);
	LG_CHECK(parsedOpt->comments.size() == 1);
	LG_CHECK(!parseClipboardJson(QByteArrayLiteral("hello world")).has_value());
	LG_CHECK(!parseClipboardJson(QByteArrayLiteral("{\"foo\":1}")).has_value());

	// 3. Paste into same graph with offset: fresh IDs, preserved properties/pinDefaults, remapped internal wire
	const QPointF delta(120.0, 80.0);
	const PasteResult pastedFn = pasteClipboardPayload(doc, fn, *parsedOpt, types, catalog, delta);
	LG_CHECK(pastedFn.createdNodeIds.size() == 2);
	LG_CHECK(pastedFn.createdWires.size() == 1);
	LG_CHECK(pastedFn.createdCommentIds.size() == 1);
	LG_CHECK(pastedFn.createdNodeIds[0] != fnSeq && pastedFn.createdNodeIds[1] != fnLog);
	const NodeInstance *newSeq = fn.findNode(pastedFn.createdNodeIds[0]);
	const NodeInstance *newLog = fn.findNode(pastedFn.createdNodeIds[1]);
	LG_CHECK(newSeq != nullptr && newLog != nullptr);
	LG_CHECK(newSeq->properties.value(QStringLiteral("pinCount")).toInt() == 3);
	LG_CHECK(newSeq->position == QPointF(20.0, 80.0));
	LG_CHECK(newLog->pinDefaultValues.value(QStringLiteral("message")).toString() == QStringLiteral("CopiedSeqLog"));
	LG_CHECK(pastedFn.createdWires[0].fromNodeId == pastedFn.createdNodeIds[0]);
	LG_CHECK(pastedFn.createdWires[0].fromPinId == QStringLiteral("then_2"));
	LG_CHECK(pastedFn.createdWires[0].toNodeId == pastedFn.createdNodeIds[1]);
	LG_CHECK(fn.comments.size() == 2);
	LG_CHECK(fn.comments.back().id == pastedFn.createdCommentIds[0]);
	LG_CHECK(fn.comments.back().position == QPointF(-10.0, 30.0));

	// 4. Cross-graph & cross-document safety: Return node skipped in EventGraph; unknown descriptor skipped; missing var safe
	const quint64 fnGetVar = fn.addNode(QStringLiteral("core.var.get"), QPointF(0.0, 200.0), {{QStringLiteral("variableId"), QStringLiteral("v_hp")}});
	const auto crossPayload = serializeClipboardSelection(fn, {fnRet, fnGetVar}, {});
	LG_CHECK(crossPayload.has_value());
	ClipboardPayload withUnknown = *crossPayload;
	NodeInstance unknownNode;
	unknownNode.id = 9999;
	unknownNode.descriptorId = QStringLiteral("missing.unknown.node");
	withUnknown.nodes.push_back(unknownNode);

	BlueprintDocument otherDoc;
	otherDoc.className = QStringLiteral("OtherDoc");
	const PasteResult pastedEvent = pasteClipboardPayload(otherDoc, otherDoc.eventGraph(), withUnknown, types, catalog, QPointF());
	LG_CHECK(pastedEvent.skippedNodeCount == 2);
	LG_CHECK(pastedEvent.createdNodeIds.size() == 1);

	// 5. BlueprintDocument::operator== snapshot invariant (even when m_nextId differs)
	BlueprintDocument snapshotA = doc;
	LG_CHECK(snapshotA == doc);
	const quint64 extraNode = doc.eventGraph().addNode(QStringLiteral("core.event.init"), QPointF());
	LG_CHECK(snapshotA != doc);
	doc.eventGraph().removeNode(extraNode);
	LG_CHECK(snapshotA == doc);
	doc.variables[0].name = QStringLiteral("maxHealth");
	LG_CHECK(snapshotA != doc);
	doc = snapshotA;
	LG_CHECK(snapshotA == doc);
}

QString testPhase4ACollectionsCastAndIsValid()
{
	TypeRegistry types = TypeRegistry::createDefault();
	types.registerType({
		QStringLiteral("unigine.object_mesh_static"),
		QStringLiteral("ObjectMeshStatic"),
		QStringLiteral("ObjectMeshStatic"),
		QStringLiteral("null"),
		QStringLiteral("#3B9EFF"),
		QStringLiteral("unigine.object"),
		false,
		false,
		QString()
	});

	// 1. Compositional array<T> type rules
	LG_CHECK(types.isValidType(QStringLiteral("array<core.float>")));
	LG_CHECK(types.isValidType(QStringLiteral("array<unigine.node>")));
	LG_CHECK(!types.isValidType(QStringLiteral("array<array<core.float>>")));
	LG_CHECK(!types.isValidType(QStringLiteral("array<core.exec>")));
	LG_CHECK(types.csharpTypeFor(QStringLiteral("array<core.float>")) == QStringLiteral("List<float>"));
	LG_CHECK(types.displayNameForType(QStringLiteral("array<core.float>")) == QStringLiteral("Float[]"));
	LG_CHECK(types.displayNameForType(QStringLiteral("array<core.any>")) == QStringLiteral("Array"));
	LG_CHECK(types.canConnect(QStringLiteral("array<core.float>"), QStringLiteral("array<core.any>")));
	LG_CHECK(!types.canConnect(QStringLiteral("core.float"), QStringLiteral("array<core.any>")));
	LG_CHECK(!types.canConnect(QStringLiteral("array<core.float>"), QStringLiteral("array<core.int>")));
	LG_CHECK(!types.canConnect(QStringLiteral("array<unigine.object>"), QStringLiteral("array<unigine.node>"))); // List<T> invariance
	LG_CHECK(types.canConnect(QStringLiteral("array<core.float>"), QStringLiteral("core.any")));
	LG_CHECK(types.formatLiteralCSharp(QStringLiteral("array<core.float>"), QJsonValue()) == QStringLiteral("new List<float>()"));
	LG_CHECK(types.formatLiteralCSharp(QStringLiteral("array<core.int>"), QJsonArray{1, 2, 3}) == QStringLiteral("new List<int> { 1, 2, 3 }"));

	NodeCatalog catalog;
	registerCoreNodes(catalog);

	// 2. Build realistic Phase 4A BlueprintDocument
	BlueprintDocument doc;
	doc.className = QStringLiteral("Phase4AVerifyComponent");
	doc.variables = {
		{QStringLiteral("v_scores"), QStringLiteral("scores"), QStringLiteral("array<core.float>"), QJsonArray{1.5, 2.5}, true, QStringLiteral("Collections"), QString()},
		{QStringLiteral("v_targets"), QStringLiteral("targets"), QStringLiteral("array<unigine.node>"), QJsonArray{}, true, QStringLiteral("Collections"), QString()},
		{QStringLiteral("v_sum"), QStringLiteral("lastSum"), QStringLiteral("core.float"), 0.0, true, QStringLiteral("Collections"), QString()}
	};

	// User function: SumScores(List<float> values) -> float
	FunctionGraph sumFn;
	sumFn.id = QStringLiteral("func_sum_scores");
	sumFn.name = QStringLiteral("SumScores");
	sumFn.isEventGraph = false;
	sumFn.inputs = {
		{QStringLiteral("p_vals"), QStringLiteral("values"), QStringLiteral("array<core.float>"), QJsonArray{}}
	};
	sumFn.outputs = {
		{QStringLiteral("p_total"), QStringLiteral("total"), QStringLiteral("core.float"), 0.0}
	};

	const quint64 fnEntry = sumFn.addNode(QStringLiteral("core.func.entry"));
	const quint64 fnLen = sumFn.addNode(QStringLiteral("core.array.length"), {}, {{QStringLiteral("elementTypeId"), QStringLiteral("core.float")}});
	const quint64 fnGet = sumFn.addNode(QStringLiteral("core.array.get"), {}, {{QStringLiteral("elementTypeId"), QStringLiteral("core.float")}});
	if (auto *gn = sumFn.findNode(fnGet))
		gn->pinDefaultValues.insert(QStringLiteral("index"), 0);
	const quint64 fnContains = sumFn.addNode(QStringLiteral("core.array.contains"), {}, {{QStringLiteral("elementTypeId"), QStringLiteral("core.float")}});
	if (auto *cn = sumFn.findNode(fnContains))
		cn->pinDefaultValues.insert(QStringLiteral("item"), 2.5);
	const quint64 fnFind = sumFn.addNode(QStringLiteral("core.array.find"), {}, {{QStringLiteral("elementTypeId"), QStringLiteral("core.float")}});
	if (auto *fn = sumFn.findNode(fnFind))
		fn->pinDefaultValues.insert(QStringLiteral("item"), 1.5);
	const quint64 fnForEach = sumFn.addNode(QStringLiteral("core.array.for_each"), {}, {{QStringLiteral("elementTypeId"), QStringLiteral("core.float")}});
	const quint64 fnCmpNeg = sumFn.addNode(QStringLiteral("core.logic.compare_float"), {}, {{QStringLiteral("op"), QStringLiteral("<")}});
	if (auto *cn = sumFn.findNode(fnCmpNeg))
		cn->pinDefaultValues.insert(QStringLiteral("b"), 0.0);
	const quint64 fnBreakBranch = sumFn.addNode(QStringLiteral("core.flow.branch"));
	const quint64 fnGetSum = sumFn.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_sum")}});
	const quint64 fnAddSum = sumFn.addNode(QStringLiteral("core.math.add_float"));
	const quint64 fnSetSum = sumFn.addNode(QStringLiteral("core.var.set"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_sum")}});
	const quint64 fnBranchFound = sumFn.addNode(QStringLiteral("core.flow.branch"));
	const quint64 fnRet = sumFn.addNode(QStringLiteral("core.func.return"));
	const quint64 fnLogInfo = sumFn.addNode(QStringLiteral("unigine.debug.log_message"));
	const quint64 fnAddCount = sumFn.addNode(QStringLiteral("core.math.add_int"));
	const quint64 fnToStr = sumFn.addNode(QStringLiteral("core.string.to_string"));

	sumFn.addWire(fnEntry, QStringLiteral("exec"), fnForEach, QStringLiteral("exec"));
	sumFn.addWire(fnEntry, QStringLiteral("p_vals"), fnForEach, QStringLiteral("array"));
	sumFn.addWire(fnEntry, QStringLiteral("p_vals"), fnLen, QStringLiteral("array"));
	sumFn.addWire(fnEntry, QStringLiteral("p_vals"), fnGet, QStringLiteral("array"));
	sumFn.addWire(fnEntry, QStringLiteral("p_vals"), fnContains, QStringLiteral("array"));
	sumFn.addWire(fnEntry, QStringLiteral("p_vals"), fnFind, QStringLiteral("array"));

	sumFn.addWire(fnForEach, QStringLiteral("element"), fnCmpNeg, QStringLiteral("a"));
	sumFn.addWire(fnForEach, QStringLiteral("body"), fnBreakBranch, QStringLiteral("exec"));
	sumFn.addWire(fnCmpNeg, QStringLiteral("result"), fnBreakBranch, QStringLiteral("condition"));
	sumFn.addWire(fnBreakBranch, QStringLiteral("true"), fnForEach, QStringLiteral("break"));
	sumFn.addWire(fnBreakBranch, QStringLiteral("false"), fnSetSum, QStringLiteral("exec"));
	sumFn.addWire(fnGetSum, QStringLiteral("value"), fnAddSum, QStringLiteral("a"));
	sumFn.addWire(fnForEach, QStringLiteral("element"), fnAddSum, QStringLiteral("b"));
	sumFn.addWire(fnAddSum, QStringLiteral("result"), fnSetSum, QStringLiteral("value"));

	sumFn.addWire(fnLen, QStringLiteral("length"), fnAddCount, QStringLiteral("a"));
	sumFn.addWire(fnFind, QStringLiteral("index"), fnAddCount, QStringLiteral("b"));
	sumFn.addWire(fnAddCount, QStringLiteral("result"), fnToStr, QStringLiteral("value"));
	sumFn.addWire(fnToStr, QStringLiteral("result"), fnLogInfo, QStringLiteral("message"));

	sumFn.addWire(fnForEach, QStringLiteral("completed"), fnBranchFound, QStringLiteral("exec"));
	sumFn.addWire(fnContains, QStringLiteral("found"), fnBranchFound, QStringLiteral("condition"));
	sumFn.addWire(fnBranchFound, QStringLiteral("true"), fnLogInfo, QStringLiteral("exec"));
	sumFn.addWire(fnLogInfo, QStringLiteral("exec"), fnRet, QStringLiteral("exec"));
	sumFn.addWire(fnBranchFound, QStringLiteral("false"), fnRet, QStringLiteral("exec"));
	sumFn.addWire(fnGet, QStringLiteral("item"), fnRet, QStringLiteral("p_total"));

	doc.graphs.push_back(std::move(sumFn));

	// EventGraph: MakeArray -> Set scores -> Add -> Set -> RemoveAt -> RemoveItem -> Clear -> Call SumScores -> GetNodeByName -> IsValid -> IsValid? -> CastTo(Mesh & Component)
	FunctionGraph &eg = doc.eventGraph();
	const quint64 nInit = eg.addNode(QStringLiteral("core.event.init"));
	const quint64 nMake = eg.addNode(QStringLiteral("core.array.make"), {}, {
		{QStringLiteral("elementTypeId"), QStringLiteral("core.float")},
		{QStringLiteral("itemCount"), 3}
	});
	if (auto *mn = eg.findNode(nMake))
	{
		mn->pinDefaultValues.insert(QStringLiteral("elem_0"), 1.0);
		mn->pinDefaultValues.insert(QStringLiteral("elem_1"), 2.0);
		mn->pinDefaultValues.insert(QStringLiteral("elem_2"), -1.0);
	}
	const quint64 nSetScores = eg.addNode(QStringLiteral("core.var.set"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_scores")}});
	const quint64 nGetScores = eg.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_scores")}});
	const quint64 nArrAdd = eg.addNode(QStringLiteral("core.array.add"), {}, {{QStringLiteral("elementTypeId"), QStringLiteral("core.float")}});
	if (auto *an = eg.findNode(nArrAdd))
		an->pinDefaultValues.insert(QStringLiteral("item"), 9.5);
	const quint64 nArrSet = eg.addNode(QStringLiteral("core.array.set"), {}, {{QStringLiteral("elementTypeId"), QStringLiteral("core.float")}});
	if (auto *sn = eg.findNode(nArrSet))
	{
		sn->pinDefaultValues.insert(QStringLiteral("index"), 0);
		sn->pinDefaultValues.insert(QStringLiteral("item"), 4.2);
	}
	const quint64 nArrRemAt = eg.addNode(QStringLiteral("core.array.remove_at"), {}, {{QStringLiteral("elementTypeId"), QStringLiteral("core.float")}});
	if (auto *rn = eg.findNode(nArrRemAt))
		rn->pinDefaultValues.insert(QStringLiteral("index"), 1);
	const quint64 nArrRemItem = eg.addNode(QStringLiteral("core.array.remove_item"), {}, {{QStringLiteral("elementTypeId"), QStringLiteral("core.float")}});
	if (auto *rin = eg.findNode(nArrRemItem))
		rin->pinDefaultValues.insert(QStringLiteral("item"), 9.5);
	const quint64 nCallSum = eg.addNode(QStringLiteral("core.func.call"), {}, {{QStringLiteral("graphId"), QStringLiteral("func_sum_scores")}});
	const quint64 nArrClear = eg.addNode(QStringLiteral("core.array.clear"), {}, {{QStringLiteral("elementTypeId"), QStringLiteral("core.float")}});

	const quint64 nGetNode = eg.addNode(QStringLiteral("unigine.world.get_node_by_name"));
	if (auto *gn = eg.findNode(nGetNode))
		gn->pinDefaultValues.insert(QStringLiteral("name"), QStringLiteral("Player"));
	const quint64 nIsValidExec = eg.addNode(QStringLiteral("core.flow.is_valid"));
	const quint64 nIsValidPure = eg.addNode(QStringLiteral("core.logic.is_valid"));
	const quint64 nCastMesh = eg.addNode(QStringLiteral("core.flow.cast"), {}, {{QStringLiteral("targetTypeId"), QStringLiteral("unigine.object_mesh_static")}});
	const quint64 nCastComp = eg.addNode(QStringLiteral("core.flow.cast"), {}, {{QStringLiteral("targetTypeId"), QStringLiteral("unigine.component")}});
	const quint64 nLogValid = eg.addNode(QStringLiteral("unigine.debug.log_message"));
	const quint64 nLogInvalid = eg.addNode(QStringLiteral("unigine.debug.log_message"));
	if (auto *li = eg.findNode(nLogInvalid))
		li->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("MissingNode"));
	const quint64 nLogMerge = eg.addNode(QStringLiteral("unigine.debug.log_message"));

	eg.addWire(nInit, QStringLiteral("exec"), nSetScores, QStringLiteral("exec"));
	eg.addWire(nMake, QStringLiteral("array"), nSetScores, QStringLiteral("value"));
	eg.addWire(nSetScores, QStringLiteral("exec"), nArrAdd, QStringLiteral("exec"));
	eg.addWire(nGetScores, QStringLiteral("value"), nArrAdd, QStringLiteral("array"));
	eg.addWire(nArrAdd, QStringLiteral("exec"), nArrSet, QStringLiteral("exec"));
	eg.addWire(nGetScores, QStringLiteral("value"), nArrSet, QStringLiteral("array"));
	eg.addWire(nArrSet, QStringLiteral("exec"), nArrRemAt, QStringLiteral("exec"));
	eg.addWire(nGetScores, QStringLiteral("value"), nArrRemAt, QStringLiteral("array"));
	eg.addWire(nArrRemAt, QStringLiteral("exec"), nArrRemItem, QStringLiteral("exec"));
	eg.addWire(nGetScores, QStringLiteral("value"), nArrRemItem, QStringLiteral("array"));
	eg.addWire(nArrRemItem, QStringLiteral("exec"), nCallSum, QStringLiteral("exec"));
	eg.addWire(nGetScores, QStringLiteral("value"), nCallSum, QStringLiteral("p_vals"));
	eg.addWire(nCallSum, QStringLiteral("exec"), nArrClear, QStringLiteral("exec"));
	eg.addWire(nGetScores, QStringLiteral("value"), nArrClear, QStringLiteral("array"));

	eg.addWire(nArrClear, QStringLiteral("exec"), nGetNode, QStringLiteral("exec"));
	eg.addWire(nGetNode, QStringLiteral("exec"), nIsValidExec, QStringLiteral("exec"));
	eg.addWire(nGetNode, QStringLiteral("node"), nIsValidExec, QStringLiteral("object"));
	eg.addWire(nGetNode, QStringLiteral("node"), nIsValidPure, QStringLiteral("object"));
	eg.addWire(nIsValidExec, QStringLiteral("valid"), nCastMesh, QStringLiteral("exec"));
	eg.addWire(nGetNode, QStringLiteral("node"), nCastMesh, QStringLiteral("object"));
	eg.addWire(nCastMesh, QStringLiteral("success"), nCastComp, QStringLiteral("exec"));
	eg.addWire(nCastMesh, QStringLiteral("result"), nCastComp, QStringLiteral("object"));
	eg.addWire(nCastComp, QStringLiteral("success"), nLogValid, QStringLiteral("exec"));
	eg.addWire(nIsValidPure, QStringLiteral("valid"), nLogValid, QStringLiteral("message"));
	eg.addWire(nIsValidExec, QStringLiteral("not_valid"), nLogInvalid, QStringLiteral("exec"));
	eg.addWire(nLogValid, QStringLiteral("exec"), nLogMerge, QStringLiteral("exec"));
	eg.addWire(nLogInvalid, QStringLiteral("exec"), nLogMerge, QStringLiteral("exec"));
	eg.addWire(nCastMesh, QStringLiteral("failed"), nLogMerge, QStringLiteral("exec"));
	eg.addWire(nCastComp, QStringLiteral("failed"), nLogMerge, QStringLiteral("exec"));

	// Verify round-trip serialization preserves array<T> variables, params & properties
	QString err;
	const auto parsed = BlueprintDocument::fromJson(doc.toJson(), &err);
	LG_CHECK(parsed.has_value());
	LG_CHECK(parsed->variables[0].typeId == QStringLiteral("array<core.float>"));
	LG_CHECK(parsed->variables[0].defaultValue.toArray().size() == 2);
	LG_CHECK(parsed->graphs[1].inputs[0].typeId == QStringLiteral("array<core.float>"));

	const CSharpComponentBackend backend;
	const CompileResult res = backend.compile(*parsed, types, catalog);
	if (!res.ok)
	{
		for (const CompileDiagnostic &d : res.diagnostics)
			std::cerr << "Phase4A CompileDiagnostic: " << d.message.toStdString() << "\n";
	}
	LG_CHECK(res.ok);
	LG_CHECK(res.generatedCode.contains(QStringLiteral("using System.Collections.Generic;")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("public List<float> scores = new List<float> { 1.5f, 2.5f };")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("public List<Node> targets = new List<Node>();")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("private static bool _IsValidObject(object obj)")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("ComponentSystem.GetComponent<Component>(")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("as ObjectMeshStatic;")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("_LgArrayGet(")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("_LgArrayAdd(")));
	LG_CHECK(res.generatedCode.contains(QStringLiteral("break;")));

	// 3. Negative test: triggering For Each Break inside a Delay callback must fail compilation cleanly
	BlueprintDocument badBreakDoc;
	badBreakDoc.className = QStringLiteral("BadBreakComponent");
	badBreakDoc.variables = {
		{QStringLiteral("v_arr"), QStringLiteral("items"), QStringLiteral("array<core.int>"), QJsonArray{1, 2}, true, QString(), QString()}
	};
	FunctionGraph &bg = badBreakDoc.eventGraph();
	const quint64 bInit = bg.addNode(QStringLiteral("core.event.init"));
	const quint64 bGet = bg.addNode(QStringLiteral("core.var.get"), {}, {{QStringLiteral("variableId"), QStringLiteral("v_arr")}});
	const quint64 bFor = bg.addNode(QStringLiteral("core.array.for_each"), {}, {{QStringLiteral("elementTypeId"), QStringLiteral("core.int")}});
	const quint64 bDelay = bg.addNode(QStringLiteral("core.time.delay"));
	bg.addWire(bInit, QStringLiteral("exec"), bFor, QStringLiteral("exec"));
	bg.addWire(bGet, QStringLiteral("value"), bFor, QStringLiteral("array"));
	bg.addWire(bFor, QStringLiteral("body"), bDelay, QStringLiteral("exec"));
	bg.addWire(bDelay, QStringLiteral("completed"), bFor, QStringLiteral("break"));

	const CompileResult badBreakRes = backend.compile(badBreakDoc, types, catalog);
	LG_CHECK(!badBreakRes.ok);
	const bool hasBreakErr = std::any_of(badBreakRes.diagnostics.begin(), badBreakRes.diagnostics.end(), [](const CompileDiagnostic &d) {
		return d.severity == DiagnosticSeverity::Error && d.message.contains(QStringLiteral("Break"), Qt::CaseInsensitive);
	});
	LG_CHECK(hasBreakErr);

	return res.generatedCode;
}

QString testPhase4BSearchAndCollapse()
{
	const TypeRegistry types = TypeRegistry::createDefault();
	NodeCatalog catalog;
	registerCoreNodes(catalog);
	LogicGraph::Codegen::CSharpComponentBackend backend;

	// 1. Search & Find References across EventGraph + User Function
	BlueprintDocument doc;
	doc.className = QStringLiteral("Phase4BSearchAndRefactor");
	doc.variables = {
		{QStringLiteral("v_speed"), QStringLiteral("speed"), QStringLiteral("core.float"), 2.5, true, QString(), QString()},
		{QStringLiteral("v_count"), QStringLiteral("count"), QStringLiteral("core.int"), 0, true, QString(), QString()}
	};
	doc.eventDispatchers = {
		EventDispatcherDecl{QStringLiteral("ed_hit"), QStringLiteral("OnHit"), {}}
	};

	FunctionGraph helper;
	helper.id = QStringLiteral("fn_helper");
	helper.name = QStringLiteral("ApplyBoost");
	helper.isEventGraph = false;
	helper.isPure = false;
	const quint64 fnEntry = helper.addNode(QStringLiteral("core.func.entry"), QPointF(-200.0, 0.0));
	const quint64 fnSetSpd = helper.addNode(QStringLiteral("core.var.set"), QPointF(0.0, 0.0), {{QStringLiteral("variableId"), QStringLiteral("v_speed")}});
	const quint64 fnCallDisp = helper.addNode(QStringLiteral("core.event.call_dispatcher"), QPointF(240.0, 0.0), {{QStringLiteral("dispatcherId"), QStringLiteral("ed_hit")}});
	const quint64 fnRet = helper.addNode(QStringLiteral("core.func.return"), QPointF(480.0, 0.0));
	helper.addWire(fnEntry, QStringLiteral("exec"), fnSetSpd, QStringLiteral("exec"));
	helper.addWire(fnSetSpd, QStringLiteral("exec"), fnCallDisp, QStringLiteral("exec"));
	helper.addWire(fnCallDisp, QStringLiteral("exec"), fnRet, QStringLiteral("exec"));
	doc.graphs.push_back(std::move(helper));

	FunctionGraph &eg = doc.eventGraph();
	const quint64 nInit = eg.addNode(QStringLiteral("core.event.init"), QPointF(-420.0, 0.0));
	const quint64 nBind = eg.addNode(QStringLiteral("core.event.bind_dispatcher"), QPointF(-160.0, 0.0), {{QStringLiteral("dispatcherId"), QStringLiteral("ed_hit")}});
	const quint64 nCallHelper = eg.addNode(QStringLiteral("core.func.call"), QPointF(100.0, 0.0), {{QStringLiteral("graphId"), QStringLiteral("fn_helper")}});
	const quint64 nGetSpd = eg.addNode(QStringLiteral("core.var.get"), QPointF(-120.0, 220.0), {{QStringLiteral("variableId"), QStringLiteral("v_speed")}});
	const quint64 nMul = eg.addNode(QStringLiteral("core.math.mul_float"), QPointF(120.0, 180.0));
	const quint64 nAdd = eg.addNode(QStringLiteral("core.math.add_float"), QPointF(340.0, 220.0));
	const quint64 nLog = eg.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(600.0, 180.0));
	if (NodeInstance *logNode = eg.findNode(nLog))
		logNode->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("MagicPinMarker"));
	if (NodeInstance *mulNode = eg.findNode(nMul))
		mulNode->pinDefaultValues.insert(QStringLiteral("b"), 2.0);
	eg.comments.push_back(CommentBox{eg.allocateId(), QStringLiteral("Movement Zone"), QPointF(-200.0, 120.0), QSizeF(420.0, 220.0), QStringLiteral("#47809D")});

	eg.addWire(nInit, QStringLiteral("exec"), nBind, QStringLiteral("exec"));
	eg.addWire(nBind, QStringLiteral("exec"), nCallHelper, QStringLiteral("exec"));
	eg.addWire(nCallHelper, QStringLiteral("exec"), nLog, QStringLiteral("exec"));
	eg.addWire(nGetSpd, QStringLiteral("value"), nMul, QStringLiteral("a"));
	eg.addWire(nGetSpd, QStringLiteral("value"), nAdd, QStringLiteral("a"));
	eg.addWire(nMul, QStringLiteral("result"), nAdd, QStringLiteral("b"));
	eg.addWire(nAdd, QStringLiteral("result"), nLog, QStringLiteral("message"));

	const auto markerMatches = searchBlueprint(doc, types, catalog, QStringLiteral("magicpinmarker"));
	LG_CHECK(markerMatches.size() == 1);
	LG_CHECK(markerMatches[0].targetKind == SearchTargetKind::Node);
	LG_CHECK(markerMatches[0].targetId == nLog);
	LG_CHECK(markerMatches[0].detail.contains(QStringLiteral("MagicPinMarker")));

	const auto commentMatches = searchBlueprint(doc, types, catalog, QStringLiteral("movement zone"));
	LG_CHECK(commentMatches.size() == 1);
	LG_CHECK(commentMatches[0].targetKind == SearchTargetKind::Comment);
	LG_CHECK(commentMatches[0].graphId == eg.id);

	const auto varRefs = findVariableReferences(doc, types, catalog, QStringLiteral("v_speed"));
	LG_CHECK(varRefs.size() == 2);
	const bool hasVarRead = std::any_of(varRefs.begin(), varRefs.end(), [&](const SearchMatch &m) {
		return m.graphId == eg.id && m.detail == QStringLiteral("Read (Get)");
	});
	const bool hasVarWrite = std::any_of(varRefs.begin(), varRefs.end(), [&](const SearchMatch &m) {
		return m.graphId == QStringLiteral("fn_helper") && m.detail == QStringLiteral("Write (Set)");
	});
	LG_CHECK(hasVarRead && hasVarWrite);

	const auto fnRefs = findFunctionReferences(doc, types, catalog, QStringLiteral("fn_helper"));
	LG_CHECK(fnRefs.size() == 1 && fnRefs[0].targetId == nCallHelper);

	const auto dispRefs = findEventDispatcherReferences(doc, types, catalog, QStringLiteral("ed_hit"));
	LG_CHECK(dispRefs.size() == 2);

	// 2. Collapse Pure cluster with fan-in deduplication (nGetSpd feeds both nMul and nAdd)
	const CollapseResult pureCollapse = collapseSelectionToFunction(
		doc,
		eg.id,
		{nMul, nAdd},
		{},
		QStringLiteral("ComputeBoosted"),
		types,
		catalog);
	LG_CHECK(pureCollapse.ok);
	LG_CHECK(pureCollapse.isPure);
	LG_CHECK(pureCollapse.inputCount == 1);
	LG_CHECK(pureCollapse.outputCount == 1);
	LG_CHECK(pureCollapse.callNodeId != 0);
	LG_CHECK(doc.eventGraph().findNode(nMul) == nullptr);
	LG_CHECK(doc.eventGraph().findNode(nAdd) == nullptr);
	LG_CHECK(doc.eventGraph().findNode(pureCollapse.callNodeId) != nullptr);

	const CompileResult pureCompileRes = backend.compile(doc, types, catalog);
	LG_CHECK(pureCompileRes.ok);

	// 3. Negative guardrails: invalid collapses must fail and leave document untouched
	const BlueprintDocument snapshotBefore = doc;
	{
		const CollapseResult entryErr = collapseSelectionToFunction(
			doc, doc.eventGraph().id, {nInit, nLog}, {}, QStringLiteral("ShouldFail"), types, catalog);
		LG_CHECK(!entryErr.ok);
		LG_CHECK(doc == snapshotBefore);

		BlueprintDocument branchDoc;
		FunctionGraph &bg = branchDoc.eventGraph();
		const quint64 bInit = bg.addNode(QStringLiteral("core.event.init"));
		const quint64 bBranch = bg.addNode(QStringLiteral("core.flow.branch"));
		const quint64 bLogA = bg.addNode(QStringLiteral("unigine.debug.log_message"));
		const quint64 bLogB = bg.addNode(QStringLiteral("unigine.debug.log_message"));
		bg.addWire(bInit, QStringLiteral("exec"), bBranch, QStringLiteral("exec"));
		bg.addWire(bBranch, QStringLiteral("true"), bLogA, QStringLiteral("exec"));
		bg.addWire(bBranch, QStringLiteral("false"), bLogB, QStringLiteral("exec"));
		const BlueprintDocument branchBefore = branchDoc;
		const CollapseResult divErr = collapseSelectionToFunction(
			branchDoc, bg.id, {bBranch}, {}, QStringLiteral("BadBranch"), types, catalog);
		LG_CHECK(!divErr.ok);
		LG_CHECK(branchDoc == branchBefore);

		BlueprintDocument multiPureDoc;
		FunctionGraph &mg = multiPureDoc.eventGraph();
		const quint64 mAdd = mg.addNode(QStringLiteral("core.math.add_int"));
		const quint64 mSub = mg.addNode(QStringLiteral("core.math.sub_int"));
		const quint64 mLog1 = mg.addNode(QStringLiteral("unigine.debug.log_message"));
		const quint64 mLog2 = mg.addNode(QStringLiteral("unigine.debug.log_message"));
		mg.addWire(mAdd, QStringLiteral("result"), mLog1, QStringLiteral("message"));
		mg.addWire(mSub, QStringLiteral("result"), mLog2, QStringLiteral("message"));
		const BlueprintDocument multiBefore = multiPureDoc;
		const CollapseResult multiPureErr = collapseSelectionToFunction(
			multiPureDoc, mg.id, {mAdd, mSub}, {}, QStringLiteral("TwoOuts"), types, catalog);
		LG_CHECK(!multiPureErr.ok);
		LG_CHECK(multiPureDoc == multiBefore);

		BlueprintDocument breakDoc;
		FunctionGraph &kg = breakDoc.eventGraph();
		const quint64 kBrk = kg.addNode(QStringLiteral("core.flow.break_loop"));
		const BlueprintDocument breakBefore = breakDoc;
		const CollapseResult breakErr = collapseSelectionToFunction(
			breakDoc, kg.id, {kBrk}, {}, QStringLiteral("BadBreak"), types, catalog);
		LG_CHECK(!breakErr.ok);
		LG_CHECK(breakDoc == breakBefore);
	}

	// 4. Collapse Impure cluster with exec in/out, data in/out, and enclosed comment box
	BlueprintDocument impDoc;
	impDoc.className = QStringLiteral("Phase4BImpureCollapseComponent");
	impDoc.variables = {
		{QStringLiteral("v_step"), QStringLiteral("stepAmount"), QStringLiteral("core.int"), 3, true, QString(), QString()},
		{QStringLiteral("v_acc"), QStringLiteral("accumulator"), QStringLiteral("core.int"), 0, true, QString(), QString()}
	};
	FunctionGraph &ig = impDoc.eventGraph();
	const quint64 iInit = ig.addNode(QStringLiteral("core.event.init"), QPointF(-420.0, 0.0));
	const quint64 iGetStep = ig.addNode(QStringLiteral("core.var.get"), QPointF(-380.0, 180.0), {{QStringLiteral("variableId"), QStringLiteral("v_step")}});
	const quint64 iAdd = ig.addNode(QStringLiteral("core.math.add_int"), QPointF(-80.0, 140.0));
	if (NodeInstance *addN = ig.findNode(iAdd))
		addN->pinDefaultValues.insert(QStringLiteral("b"), 10);
	const quint64 iSetAcc = ig.addNode(QStringLiteral("core.var.set"), QPointF(160.0, 0.0), {{QStringLiteral("variableId"), QStringLiteral("v_acc")}});
	const quint64 iLogInner = ig.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(380.0, 0.0));
	if (NodeInstance *logInner = ig.findNode(iLogInner))
		logInner->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("InsideCollapsedStep"));
	const quint64 iAfterLog = ig.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(720.0, 40.0));
	ig.comments.push_back(CommentBox{ig.allocateId(), QStringLiteral("Step Cluster"), QPointF(-140.0, -40.0), QSizeF(660.0, 260.0), QStringLiteral("#47809D")});

	ig.addWire(iInit, QStringLiteral("exec"), iSetAcc, QStringLiteral("exec"));
	ig.addWire(iGetStep, QStringLiteral("value"), iAdd, QStringLiteral("a"));
	ig.addWire(iAdd, QStringLiteral("result"), iSetAcc, QStringLiteral("value"));
	ig.addWire(iSetAcc, QStringLiteral("exec"), iLogInner, QStringLiteral("exec"));
	ig.addWire(iLogInner, QStringLiteral("exec"), iAfterLog, QStringLiteral("exec"));
	ig.addWire(iAdd, QStringLiteral("result"), iAfterLog, QStringLiteral("message"));

	const CollapseResult impCollapse = collapseSelectionToFunction(
		impDoc,
		ig.id,
		{iAdd, iSetAcc, iLogInner},
		{},
		QStringLiteral("ApplyStep"),
		types,
		catalog);
	LG_CHECK(impCollapse.ok);
	LG_CHECK(!impCollapse.isPure);
	LG_CHECK(impCollapse.inputCount == 1);
	LG_CHECK(impCollapse.outputCount == 1);
	LG_CHECK(impDoc.eventGraph().comments.empty());
	const FunctionGraph *createdImpFn = impDoc.findGraph(impCollapse.newGraphId);
	LG_CHECK(createdImpFn != nullptr && !createdImpFn->isPure);
	LG_CHECK(createdImpFn->comments.size() == 1 && createdImpFn->comments[0].title == QStringLiteral("Step Cluster"));

	const CompileResult impCompileRes = backend.compile(impDoc, types, catalog);
	LG_CHECK(impCompileRes.ok);
	LG_CHECK(impCompileRes.generatedCode.contains(QStringLiteral("private int ApplyStep(int stepAmount)")));
	LG_CHECK(impCompileRes.generatedCode.contains(QStringLiteral("ApplyStep(stepAmount);")));

	return impCompileRes.generatedCode;
}

QString testPhase4CDebugInstrumentation()
{
	const TypeRegistry types = TypeRegistry::createDefault();
	NodeCatalog catalog;
	registerCoreNodes(catalog);
	LogicGraph::Codegen::CSharpComponentBackend backend;

	BlueprintDocument doc;
	doc.className = QStringLiteral("Phase4CDebugComponent");
	doc.variables = {
		{QStringLiteral("v_speed"), QStringLiteral("speed"), QStringLiteral("core.float"), 4.25, true, QString(), QString()},
		{QStringLiteral("v_count"), QStringLiteral("count"), QStringLiteral("core.int"), 3, true, QString(), QString()},
		{QStringLiteral("v_label"), QStringLiteral("label"), QStringLiteral("core.string"), QStringLiteral("Tracer"), true, QString(), QString()},
		{QStringLiteral("v_target"), QStringLiteral("targetNode"), QStringLiteral("unigine.node"), QJsonValue(), true, QString(), QString()},
		{QStringLiteral("v_scores"), QStringLiteral("scores"), QStringLiteral("array<core.int>"), QJsonArray{10, 20}, true, QString(), QString()}
	};

	FunctionGraph fn;
	fn.id = QStringLiteral("fn_bonus");
	fn.name = QStringLiteral("ComputeBonus");
	fn.isEventGraph = false;
	fn.isPure = true;
	fn.inputs = {
		{QStringLiteral("p_in"), QStringLiteral("baseVal"), QStringLiteral("core.float"), 1.0}
	};
	fn.outputs = {
		{QStringLiteral("p_out"), QStringLiteral("bonus"), QStringLiteral("core.float"), QJsonValue()}
	};
	const quint64 fnEntry = fn.addNode(QStringLiteral("core.func.entry"), QPointF(-240.0, 0.0));
	const quint64 fnAdd = fn.addNode(QStringLiteral("core.math.add_float"), QPointF(0.0, 0.0));
	if (NodeInstance *addN = fn.findNode(fnAdd))
		addN->pinDefaultValues.insert(QStringLiteral("b"), 2.5);
	const quint64 fnRet = fn.addNode(QStringLiteral("core.func.return"), QPointF(240.0, 0.0));
	fn.addWire(fnEntry, QStringLiteral("p_in"), fnAdd, QStringLiteral("a"));
	fn.addWire(fnAdd, QStringLiteral("result"), fnRet, QStringLiteral("p_out"));
	doc.graphs.push_back(std::move(fn));

	FunctionGraph &eg = doc.eventGraph();
	const quint64 nInit = eg.addNode(QStringLiteral("core.event.init"), QPointF(-400.0, 0.0));
	const quint64 nFor = eg.addNode(QStringLiteral("core.flow.for_loop"), QPointF(-140.0, 0.0));
	if (NodeInstance *forN = eg.findNode(nFor))
	{
		forN->pinDefaultValues.insert(QStringLiteral("first"), 0);
		forN->pinDefaultValues.insert(QStringLiteral("last"), 2);
	}
	const quint64 nBranch = eg.addNode(
		QStringLiteral("core.flow.branch"),
		QPointF(140.0, 0.0),
		{{QStringLiteral("breakpoint"), true}});
	const quint64 nGetSpd = eg.addNode(QStringLiteral("core.var.get"), QPointF(-140.0, 200.0), {{QStringLiteral("variableId"), QStringLiteral("v_speed")}});
	const quint64 nCmp = eg.addNode(QStringLiteral("core.logic.compare_float"), QPointF(0.0, 120.0), {{QStringLiteral("op"), QStringLiteral(">")}});
	if (NodeInstance *cmpN = eg.findNode(nCmp))
		cmpN->pinDefaultValues.insert(QStringLiteral("b"), 1.0);
	const quint64 nCallBonus = eg.addNode(QStringLiteral("core.func.call"), QPointF(140.0, 200.0), {{QStringLiteral("graphId"), QStringLiteral("fn_bonus")}});
	const quint64 nLog = eg.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(420.0, 0.0));
	const quint64 nAfterLoop = eg.addNode(QStringLiteral("unigine.debug.log_message"), QPointF(420.0, 180.0));
	if (NodeInstance *afterN = eg.findNode(nAfterLoop))
		afterN->pinDefaultValues.insert(QStringLiteral("message"), QStringLiteral("LoopCompleted"));

	eg.addWire(nInit, QStringLiteral("exec"), nFor, QStringLiteral("exec"));
	eg.addWire(nFor, QStringLiteral("body"), nBranch, QStringLiteral("exec"));
	eg.addWire(nFor, QStringLiteral("completed"), nAfterLoop, QStringLiteral("exec"));
	eg.addWire(nGetSpd, QStringLiteral("value"), nCmp, QStringLiteral("a"));
	eg.addWire(nCmp, QStringLiteral("result"), nBranch, QStringLiteral("condition"));
	eg.addWire(nBranch, QStringLiteral("true"), nLog, QStringLiteral("exec"));
	eg.addWire(nGetSpd, QStringLiteral("value"), nCallBonus, QStringLiteral("p_in"));
	eg.addWire(nCallBonus, QStringLiteral("p_out"), nLog, QStringLiteral("message"));

	// JSON round-trip must preserve breakpoint flag cleanly
	const QJsonObject docJson = doc.toJson();
	const auto parsed = BlueprintDocument::fromJson(docJson);
	LG_CHECK(parsed.has_value());
	const NodeInstance *parsedBranch = parsed->eventGraph().findNode(nBranch);
	LG_CHECK(parsedBranch != nullptr && parsedBranch->properties.value(QStringLiteral("breakpoint")).toBool(false));

	// Release compilation must have zero debug instrumentation overhead
	const CompileResult releaseRes = backend.compile(doc, types, catalog);
	LG_CHECK(releaseRes.ok);
	LG_CHECK(!releaseRes.generatedCode.contains(QStringLiteral("_LgTrace")));
	LG_CHECK(!releaseRes.generatedCode.contains(QStringLiteral("TcpClient")));
	LG_CHECK(!releaseRes.generatedCode.contains(QStringLiteral("System.Net.Sockets")));

	// Debug compilation must emit full tracing, pause/watch runtime, and Shutdown cleanup
	CompileOptions dbgOpts;
	dbgOpts.enableDebugInstrumentation = true;
	dbgOpts.debugPort = 47891;
	const CompileResult dbgRes = backend.compile(doc, types, catalog, dbgOpts);
	LG_CHECK(dbgRes.ok);
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("using System.Net.Sockets;")));
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("private const int _LG_DBG_PORT = 47891;")));
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("_LgTrace(\"event_graph\",")));
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("_LgTrace(\"fn_bonus\",")));
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("private string _LgDbgVarsJson()")));
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("_LgDbgFmt(speed)")));
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("_LgDbgFmt(count)")));
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("_LgDbgFmt(label)")));
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("_LgDbgFmt(targetNode)")));
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("_LgDbgFmt(scores)")));
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("_LgDbgClose();")));
	LG_CHECK(dbgRes.generatedCode.contains(QStringLiteral("Engine.BACKGROUND_UPDATE.BACKGROUND_UPDATE_RENDER_NON_MINIMIZED")));

	return dbgRes.generatedCode;
}

} // namespace

int main(int argc, char *argv[])
{
	QString emitPath;
	QString catalogPath;
	QString emitApiPath;
	QString emitFuncPath;
	QString projectCatalogPath;
	QString emitProjPath;
	QString emitPhase3bPath;
	QString emitPhase4aPath;
	QString emitPhase4bPath;
	QString emitPhase4cPath;
	for (int i = 1; i + 1 < argc; ++i)
	{
		const QString arg = QString::fromLocal8Bit(argv[i]);
		if (arg == QStringLiteral("--emit-cs"))
			emitPath = QString::fromLocal8Bit(argv[i + 1]);
		else if (arg == QStringLiteral("--catalog"))
			catalogPath = QString::fromLocal8Bit(argv[i + 1]);
		else if (arg == QStringLiteral("--emit-api-cs"))
			emitApiPath = QString::fromLocal8Bit(argv[i + 1]);
		else if (arg == QStringLiteral("--emit-func-cs"))
			emitFuncPath = QString::fromLocal8Bit(argv[i + 1]);
		else if (arg == QStringLiteral("--project-catalog"))
			projectCatalogPath = QString::fromLocal8Bit(argv[i + 1]);
		else if (arg == QStringLiteral("--emit-proj-cs"))
			emitProjPath = QString::fromLocal8Bit(argv[i + 1]);
		else if (arg == QStringLiteral("--emit-phase3b-cs"))
			emitPhase3bPath = QString::fromLocal8Bit(argv[i + 1]);
		else if (arg == QStringLiteral("--emit-phase4a-cs"))
			emitPhase4aPath = QString::fromLocal8Bit(argv[i + 1]);
		else if (arg == QStringLiteral("--emit-phase4b-cs"))
			emitPhase4bPath = QString::fromLocal8Bit(argv[i + 1]);
		else if (arg == QStringLiteral("--emit-phase4c-cs"))
			emitPhase4cPath = QString::fromLocal8Bit(argv[i + 1]);
	}

	auto writeTextFile = [](const QString &path, const QString &text) -> bool {
		const QFileInfo fi(path);
		QDir().mkpath(fi.absolutePath());
		QFile outFile(path);
		if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
		{
			std::cerr << "Failed to open output path: " << path.toStdString()
				<< " (" << outFile.errorString().toStdString() << ")\n";
			return false;
		}
		QTextStream ts(&outFile);
		ts.setEncoding(QStringConverter::Utf8);
		ts << text;
		return true;
	};

	try
	{
		testTypeSystem();
		testNodeCatalogRoundTripAndSearch();
		testDocumentJsonRoundTrip();
		testPureCycleDetection();
		const QString generatedCs = testEndToEndCompile();
		if (!emitPath.isEmpty() && !writeTextFile(emitPath, generatedCs))
			return 2;

		const QString funcCs = testUserFunctionsAndCalls();
		if (!emitFuncPath.isEmpty() && !writeTextFile(emitFuncPath, funcCs))
			return 2;

		testRerouteAndCommentBoxes();
		testLegacyV1Migration();
		const QString phase3bCs = testPhase3BFlowTimersAndEvents();
		if (!emitPhase3bPath.isEmpty() && !writeTextFile(emitPhase3bPath, phase3bCs))
			return 2;
		testPhase3CClipboardAndSnapshots();
		const QString phase4aCs = testPhase4ACollectionsCastAndIsValid();
		if (!emitPhase4aPath.isEmpty() && !writeTextFile(emitPhase4aPath, phase4aCs))
			return 2;
		const QString phase4bCs = testPhase4BSearchAndCollapse();
		if (!emitPhase4bPath.isEmpty() && !writeTextFile(emitPhase4bPath, phase4bCs))
			return 2;
		const QString phase4cCs = testPhase4CDebugInstrumentation();
		if (!emitPhase4cPath.isEmpty() && !writeTextFile(emitPhase4cPath, phase4cCs))
			return 2;

		int passed = 13;
		if (!catalogPath.isEmpty())
		{
			const QString apiCs = testApiCatalogLoadAndCompile(catalogPath);
			if (!emitApiPath.isEmpty() && !writeTextFile(emitApiPath, apiCs))
				return 2;
			++passed;
		}
		if (!projectCatalogPath.isEmpty())
		{
			const QString projCs = testProjectApiCatalogAndCompile(projectCatalogPath);
			if (!emitProjPath.isEmpty() && !writeTextFile(emitProjPath, projCs))
				return 2;
			++passed;
		}

		std::cout << "All " << passed << " LogicGraphCoreTests passed.\n";
		return 0;
	}
	catch (const std::exception &ex)
	{
		std::cerr << "TEST FAILURE: " << ex.what() << "\n";
		return 1;
	}
}
