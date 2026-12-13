#include "CoreNodes.h"

#include <QJsonArray>

namespace LogicGraph::Core
{

namespace
{

const QString kColorEvent = QStringLiteral("#8C3E3E");
const QString kColorFlow = QStringLiteral("#56585C");
const QString kColorTime = QStringLiteral("#3D6E85");
const QString kColorVar = QStringLiteral("#3B7575");
const QString kColorMath = QStringLiteral("#447544");
const QString kColorVector = QStringLiteral("#3F6A78");
const QString kColorLogic = QStringLiteral("#4A4D8A");
const QString kColorString = QStringLiteral("#754D74");
const QString kColorUnigine = QStringLiteral("#8A6036");
const QString kColorDebug = QStringLiteral("#2C626B");
const QString kColorArray = QStringLiteral("#3C6382");

NodeDescriptor makeEmitterNode(
	QString id,
	QString title,
	QString category,
	QString colorHex,
	bool isPure,
	bool isEntryPoint,
	std::vector<PinDescriptor> pins,
	QJsonObject defaultProps = {},
	QString tooltip = {})
{
	NodeDescriptor d;
	d.id = std::move(id);
	d.title = std::move(title);
	d.category = std::move(category);
	d.tooltip = std::move(tooltip);
	d.headerColorHex = std::move(colorHex);
	d.isPure = isPure;
	d.isEntryPoint = isEntryPoint;
	d.pins = std::move(pins);
	d.binding.kind = QStringLiteral("emitter");
	d.defaultProperties = std::move(defaultProps);
	return d;
}

NodeDescriptor makeExprNode(
	QString id,
	QString title,
	QString category,
	QString colorHex,
	std::vector<PinDescriptor> pins,
	QString exprTemplate,
	QString tooltip = {})
{
	NodeDescriptor d;
	d.id = std::move(id);
	d.title = std::move(title);
	d.category = std::move(category);
	d.tooltip = std::move(tooltip);
	d.headerColorHex = std::move(colorHex);
	d.isPure = true;
	d.pins = std::move(pins);
	d.binding.kind = QStringLiteral("expr");
	d.binding.templateText = std::move(exprTemplate);
	return d;
}

NodeDescriptor makeMultiOutExprNode(
	QString id,
	QString title,
	QString category,
	QString colorHex,
	std::vector<PinDescriptor> pins,
	QHash<QString, QString> outExprs,
	QString tooltip = {})
{
	NodeDescriptor d;
	d.id = std::move(id);
	d.title = std::move(title);
	d.category = std::move(category);
	d.tooltip = std::move(tooltip);
	d.headerColorHex = std::move(colorHex);
	d.isPure = true;
	d.pins = std::move(pins);
	d.binding.kind = QStringLiteral("multi_out_expr");
	d.binding.outputExpressions = std::move(outExprs);
	return d;
}

NodeDescriptor makeStmtNode(
	QString id,
	QString title,
	QString category,
	QString colorHex,
	std::vector<PinDescriptor> pins,
	QString stmtTemplate,
	QString tooltip = {})
{
	NodeDescriptor d;
	d.id = std::move(id);
	d.title = std::move(title);
	d.category = std::move(category);
	d.tooltip = std::move(tooltip);
	d.headerColorHex = std::move(colorHex);
	d.isPure = false;
	d.pins = std::move(pins);
	d.binding.kind = QStringLiteral("stmt");
	d.binding.templateText = std::move(stmtTemplate);
	return d;
}

NodeDescriptor makeBinaryExpr(
	QString id,
	QString title,
	QString category,
	QString colorHex,
	const QString &typeId,
	QJsonValue defaultA,
	QJsonValue defaultB,
	QString exprTemplate)
{
	return makeExprNode(
		std::move(id),
		std::move(title),
		std::move(category),
		std::move(colorHex),
		{
			PinDescriptor::dataIn(QStringLiteral("a"), QStringLiteral("A"), typeId, std::move(defaultA)),
			PinDescriptor::dataIn(QStringLiteral("b"), QStringLiteral("B"), typeId, std::move(defaultB)),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), typeId)
		},
		std::move(exprTemplate));
}

void registerEventNodes(NodeCatalog &catalog)
{
	struct EventEntry
	{
		const char *id;
		const char *title;
		const char *method;
		const char *tooltip;
	};
	static const EventEntry kLifecycleEvents[] = {
		{"core.event.init", "Event Init", "Init", "Called once when the Component initializes."},
		{"core.event.update", "Event Update", "Update", "Called every frame."},
		{"core.event.update_physics", "Event UpdatePhysics", "UpdatePhysics", "Called every physics tick."},
		{"core.event.post_update", "Event PostUpdate", "PostUpdate", "Called after Update each frame."},
		{"core.event.shutdown", "Event Shutdown", "Shutdown", "Called when the Component shuts down."}
	};
	for (const EventEntry &e : kLifecycleEvents)
	{
		QJsonObject props;
		props[QStringLiteral("methodName")] = QString::fromLatin1(e.method);
		catalog.registerNode(makeEmitterNode(
			QString::fromLatin1(e.id),
			QString::fromLatin1(e.title),
			QStringLiteral("Events"),
			kColorEvent,
			false,
			true,
			{PinDescriptor::execOut()},
			props,
			QString::fromLatin1(e.tooltip)));
	}

	QJsonObject customProps;
	customProps[QStringLiteral("methodName")] = QStringLiteral("OnCustomEvent");
	customProps[QStringLiteral("params")] = QString();
	customProps[QStringLiteral("accessModifier")] = QStringLiteral("public");
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.event.custom"),
		QStringLiteral("Custom Event"),
		QStringLiteral("Events"),
		kColorEvent,
		false,
		true,
		{PinDescriptor::execOut()},
		customProps,
		QStringLiteral("User-defined method / event entry point.")));

	QJsonObject dispProps;
	dispProps[QStringLiteral("dispatcherId")] = QString();
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.event.call_dispatcher"),
		QStringLiteral("Call Event Dispatcher"),
		QStringLiteral("Events"),
		kColorEvent,
		false,
		false,
		{PinDescriptor::execIn(), PinDescriptor::execOut()},
		dispProps,
		QStringLiteral("Invokes a Blueprint Event Dispatcher on this component.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.event.bind_dispatcher"),
		QStringLiteral("Bind Event Dispatcher"),
		QStringLiteral("Events"),
		kColorEvent,
		false,
		false,
		{
			PinDescriptor::execIn(QStringLiteral("exec"), QStringLiteral("Bind")),
			PinDescriptor::execIn(QStringLiteral("unbind"), QStringLiteral("Unbind")),
			PinDescriptor::execOut(QStringLiteral("exec"), QStringLiteral("Exec")),
			PinDescriptor::execOut(QStringLiteral("on_event"), QStringLiteral("On Event"))
		},
		dispProps,
		QStringLiteral("Subscribes to a Blueprint Event Dispatcher and executes On Event when invoked.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.event.send_to_node"),
		QStringLiteral("Send Event To Node"),
		QStringLiteral("Events"),
		kColorEvent,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("target"), QStringLiteral("Target"), QStringLiteral("unigine.node"), QStringLiteral("__self_node")),
			PinDescriptor::dataIn(QStringLiteral("eventName"), QStringLiteral("Event Name"), QStringLiteral("core.string"), QStringLiteral("OnCustomEvent")),
			PinDescriptor::execOut()
		},
		{},
		QStringLiteral("Finds matching public parameterless method on components of target Node and invokes it.")));
}

void registerFlowNodes(NodeCatalog &catalog)
{
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.branch"),
		QStringLiteral("Branch"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("condition"), QStringLiteral("Condition"), QStringLiteral("core.bool"), false),
			PinDescriptor::execOut(QStringLiteral("true"), QStringLiteral("True")),
			PinDescriptor::execOut(QStringLiteral("false"), QStringLiteral("False"))
		}));

	QJsonObject seqProps;
	seqProps[QStringLiteral("pinCount")] = 2;
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.sequence"),
		QStringLiteral("Sequence"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::execOut(QStringLiteral("then_0"), QStringLiteral("Then 0")),
			PinDescriptor::execOut(QStringLiteral("then_1"), QStringLiteral("Then 1"))
		},
		seqProps,
		QStringLiteral("Executes output pins sequentially in order (pin count editable in Inspector).")));

	QJsonObject swIntProps;
	swIntProps[QStringLiteral("cases")] = QJsonArray{0, 1, 2};
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.switch_int"),
		QStringLiteral("Switch on Int"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("selection"), QStringLiteral("Selection"), QStringLiteral("core.int"), 0),
			PinDescriptor::execOut(QStringLiteral("default"), QStringLiteral("Default")),
			PinDescriptor::execOut(QStringLiteral("case_0"), QStringLiteral("0")),
			PinDescriptor::execOut(QStringLiteral("case_1"), QStringLiteral("1")),
			PinDescriptor::execOut(QStringLiteral("case_2"), QStringLiteral("2"))
		},
		swIntProps,
		QStringLiteral("Branches execution based on an integer selector (cases editable in Inspector).")));

	QJsonObject swStrProps;
	swStrProps[QStringLiteral("cases")] = QJsonArray{QStringLiteral("Idle"), QStringLiteral("Move")};
	swStrProps[QStringLiteral("caseSensitive")] = true;
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.switch_string"),
		QStringLiteral("Switch on String"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("selection"), QStringLiteral("Selection"), QStringLiteral("core.string"), QString()),
			PinDescriptor::execOut(QStringLiteral("default"), QStringLiteral("Default")),
			PinDescriptor::execOut(QStringLiteral("case_0"), QStringLiteral("Idle")),
			PinDescriptor::execOut(QStringLiteral("case_1"), QStringLiteral("Move"))
		},
		swStrProps,
		QStringLiteral("Branches execution based on a string selector (cases editable in Inspector).")));

	QJsonObject swEnumProps;
	swEnumProps[QStringLiteral("enumTypeId")] = QStringLiteral("unigine.input_key");
	swEnumProps[QStringLiteral("cases")] = QJsonArray{QStringLiteral("W"), QStringLiteral("A"), QStringLiteral("S"), QStringLiteral("D")};
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.switch_enum"),
		QStringLiteral("Switch on Enum"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("selection"), QStringLiteral("Selection"), QStringLiteral("core.any")),
			PinDescriptor::execOut(QStringLiteral("default"), QStringLiteral("Default")),
			PinDescriptor::execOut(QStringLiteral("case_0"), QStringLiteral("W")),
			PinDescriptor::execOut(QStringLiteral("case_1"), QStringLiteral("A")),
			PinDescriptor::execOut(QStringLiteral("case_2"), QStringLiteral("S")),
			PinDescriptor::execOut(QStringLiteral("case_3"), QStringLiteral("D"))
		},
		swEnumProps,
		QStringLiteral("Branches execution based on an enum value (enum type & cases editable in Inspector).")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.for_loop"),
		QStringLiteral("For Loop"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("first"), QStringLiteral("First Index"), QStringLiteral("core.int"), 0),
			PinDescriptor::dataIn(QStringLiteral("last"), QStringLiteral("Last Index"), QStringLiteral("core.int"), 9),
			PinDescriptor::execOut(QStringLiteral("body"), QStringLiteral("Loop Body")),
			PinDescriptor::dataOut(QStringLiteral("index"), QStringLiteral("Index"), QStringLiteral("core.int")),
			PinDescriptor::execOut(QStringLiteral("completed"), QStringLiteral("Completed"))
		}));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.while_loop"),
		QStringLiteral("While Loop"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("condition"), QStringLiteral("Condition"), QStringLiteral("core.bool"), false),
			PinDescriptor::execOut(QStringLiteral("body"), QStringLiteral("Loop Body")),
			PinDescriptor::execOut(QStringLiteral("completed"), QStringLiteral("Completed"))
		}));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.do_once"),
		QStringLiteral("Do Once"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(QStringLiteral("exec"), QStringLiteral("Exec")),
			PinDescriptor::execIn(QStringLiteral("reset"), QStringLiteral("Reset")),
			PinDescriptor::execOut(QStringLiteral("completed"), QStringLiteral("Completed"))
		}));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.flip_flop"),
		QStringLiteral("Flip Flop"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::execOut(QStringLiteral("a"), QStringLiteral("A")),
			PinDescriptor::execOut(QStringLiteral("b"), QStringLiteral("B")),
			PinDescriptor::dataOut(QStringLiteral("is_a"), QStringLiteral("Is A"), QStringLiteral("core.bool"))
		}));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.return"),
		QStringLiteral("Return"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{PinDescriptor::execIn()}));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.is_valid"),
		QStringLiteral("Is Valid"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("object"), QStringLiteral("Input Object"), QStringLiteral("core.any")),
			PinDescriptor::execOut(QStringLiteral("valid"), QStringLiteral("Is Valid")),
			PinDescriptor::execOut(QStringLiteral("not_valid"), QStringLiteral("Is Not Valid"))
		},
		{},
		QStringLiteral("Branches execution depending on whether a Node, Component, or object reference is non-null and not deleted.")));

	QJsonObject castProps;
	castProps[QStringLiteral("targetTypeId")] = QStringLiteral("unigine.object");
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.flow.cast"),
		QStringLiteral("Cast To"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("object"), QStringLiteral("Object"), QStringLiteral("core.any")),
			PinDescriptor::execOut(QStringLiteral("success"), QStringLiteral("Cast Success")),
			PinDescriptor::execOut(QStringLiteral("failed"), QStringLiteral("Cast Failed")),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("As Object"), QStringLiteral("unigine.object"))
		},
		castProps,
		QStringLiteral("Safely casts a Node or object reference to the selected UNIGINE class or C# Component.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.reroute.exec"),
		QStringLiteral("Reroute (Exec)"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(QStringLiteral("exec"), QString()),
			PinDescriptor::execOut(QStringLiteral("exec"), QString())
		},
		{},
		QStringLiteral("Compact execution wire reroute node (emits zero C# overhead).")));

	QJsonObject dataRerouteProps;
	dataRerouteProps[QStringLiteral("typeId")] = QStringLiteral("core.wildcard");
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.reroute.data"),
		QStringLiteral("Reroute"),
		QStringLiteral("Flow Control"),
		kColorFlow,
		true,
		false,
		{
			PinDescriptor::dataIn(QStringLiteral("in"), QString(), QStringLiteral("core.wildcard")),
			PinDescriptor::dataOut(QStringLiteral("out"), QString(), QStringLiteral("core.wildcard"))
		},
		dataRerouteProps,
		QStringLiteral("Compact data wire reroute node (specializes automatically and emits zero C# overhead).")));
}

void registerVariableNodes(NodeCatalog &catalog)
{
	QJsonObject varProps;
	varProps[QStringLiteral("variableId")] = QString();

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.var.get"),
		QStringLiteral("Get Variable"),
		QStringLiteral("Variables"),
		kColorVar,
		true,
		false,
		{PinDescriptor::dataOut(QStringLiteral("value"), QStringLiteral("Value"), QStringLiteral("core.any"))},
		varProps));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.var.set"),
		QStringLiteral("Set Variable"),
		QStringLiteral("Variables"),
		kColorVar,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("value"), QStringLiteral("Value"), QStringLiteral("core.any")),
			PinDescriptor::execOut(),
			PinDescriptor::dataOut(QStringLiteral("value"), QStringLiteral("Value"), QStringLiteral("core.any"))
		},
		varProps));
}

void registerMathAndVectorNodes(NodeCatalog &catalog)
{
	const QString tFloat = QStringLiteral("core.float");
	const QString tInt = QStringLiteral("core.int");
	const QString tDouble = QStringLiteral("core.double");
	const QString tVec3 = QStringLiteral("unigine.vec3");

	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.math.add_float"), QStringLiteral("Add (Float)"), QStringLiteral("Math/Float"), kColorMath, tFloat, 0.0, 0.0, QStringLiteral("({a} + {b})")));
	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.math.sub_float"), QStringLiteral("Subtract (Float)"), QStringLiteral("Math/Float"), kColorMath, tFloat, 0.0, 0.0, QStringLiteral("({a} - {b})")));
	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.math.mul_float"), QStringLiteral("Multiply (Float)"), QStringLiteral("Math/Float"), kColorMath, tFloat, 1.0, 1.0, QStringLiteral("({a} * {b})")));
	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.math.div_float"), QStringLiteral("Divide (Float)"), QStringLiteral("Math/Float"), kColorMath, tFloat, 1.0, 1.0, QStringLiteral("(MathLib.Abs({b}) > MathLib.EPSILON ? ({a}) / ({b}) : 0.0f)")));
	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.math.min_float"), QStringLiteral("Min (Float)"), QStringLiteral("Math/Float"), kColorMath, tFloat, 0.0, 0.0, QStringLiteral("MathLib.Min({a}, {b})")));
	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.math.max_float"), QStringLiteral("Max (Float)"), QStringLiteral("Math/Float"), kColorMath, tFloat, 0.0, 0.0, QStringLiteral("MathLib.Max({a}, {b})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.math.clamp_float"),
		QStringLiteral("Clamp (Float)"),
		QStringLiteral("Math/Float"),
		kColorMath,
		{
			PinDescriptor::dataIn(QStringLiteral("value"), QStringLiteral("Value"), tFloat, 0.0),
			PinDescriptor::dataIn(QStringLiteral("min"), QStringLiteral("Min"), tFloat, 0.0),
			PinDescriptor::dataIn(QStringLiteral("max"), QStringLiteral("Max"), tFloat, 1.0),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tFloat)
		},
		QStringLiteral("MathLib.Clamp({value}, {min}, {max})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.math.lerp_float"),
		QStringLiteral("Lerp (Float)"),
		QStringLiteral("Math/Float"),
		kColorMath,
		{
			PinDescriptor::dataIn(QStringLiteral("a"), QStringLiteral("A"), tFloat, 0.0),
			PinDescriptor::dataIn(QStringLiteral("b"), QStringLiteral("B"), tFloat, 1.0),
			PinDescriptor::dataIn(QStringLiteral("t"), QStringLiteral("Alpha"), tFloat, 0.5),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tFloat)
		},
		QStringLiteral("MathLib.Lerp({a}, {b}, {t})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.math.sin"),
		QStringLiteral("Sin"),
		QStringLiteral("Math/Float"),
		kColorMath,
		{
			PinDescriptor::dataIn(QStringLiteral("x"), QStringLiteral("Rad"), tFloat, 0.0),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tFloat)
		},
		QStringLiteral("MathLib.Sin({x})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.math.cos"),
		QStringLiteral("Cos"),
		QStringLiteral("Math/Float"),
		kColorMath,
		{
			PinDescriptor::dataIn(QStringLiteral("x"), QStringLiteral("Rad"), tFloat, 0.0),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tFloat)
		},
		QStringLiteral("MathLib.Cos({x})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.math.abs_float"),
		QStringLiteral("Abs (Float)"),
		QStringLiteral("Math/Float"),
		kColorMath,
		{
			PinDescriptor::dataIn(QStringLiteral("x"), QStringLiteral("X"), tFloat, 0.0),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tFloat)
		},
		QStringLiteral("MathLib.Abs({x})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.math.sqrt"),
		QStringLiteral("Sqrt"),
		QStringLiteral("Math/Float"),
		kColorMath,
		{
			PinDescriptor::dataIn(QStringLiteral("x"), QStringLiteral("X"), tFloat, 0.0),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tFloat)
		},
		QStringLiteral("MathLib.Sqrt(MathLib.Max({x}, 0.0f))")));

	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.math.add_int"), QStringLiteral("Add (Int)"), QStringLiteral("Math/Int"), kColorMath, tInt, 0, 0, QStringLiteral("({a} + {b})")));
	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.math.sub_int"), QStringLiteral("Subtract (Int)"), QStringLiteral("Math/Int"), kColorMath, tInt, 0, 0, QStringLiteral("({a} - {b})")));
	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.math.mul_int"), QStringLiteral("Multiply (Int)"), QStringLiteral("Math/Int"), kColorMath, tInt, 1, 1, QStringLiteral("({a} * {b})")));

	// Vector (Vec3)
	catalog.registerNode(makeExprNode(
		QStringLiteral("core.vec3.make"),
		QStringLiteral("Make Vec3"),
		QStringLiteral("Math/Vector"),
		kColorVector,
		{
			PinDescriptor::dataIn(QStringLiteral("x"), QStringLiteral("X"), tDouble, 0.0),
			PinDescriptor::dataIn(QStringLiteral("y"), QStringLiteral("Y"), tDouble, 0.0),
			PinDescriptor::dataIn(QStringLiteral("z"), QStringLiteral("Z"), tDouble, 0.0),
			PinDescriptor::dataOut(QStringLiteral("vec"), QStringLiteral("Vec3"), tVec3)
		},
		QStringLiteral("new Vec3({x}, {y}, {z})")));

	catalog.registerNode(makeMultiOutExprNode(
		QStringLiteral("core.vec3.break"),
		QStringLiteral("Break Vec3"),
		QStringLiteral("Math/Vector"),
		kColorVector,
		{
			PinDescriptor::dataIn(QStringLiteral("vec"), QStringLiteral("Vec3"), tVec3),
			PinDescriptor::dataOut(QStringLiteral("x"), QStringLiteral("X"), tDouble),
			PinDescriptor::dataOut(QStringLiteral("y"), QStringLiteral("Y"), tDouble),
			PinDescriptor::dataOut(QStringLiteral("z"), QStringLiteral("Z"), tDouble)
		},
		{
			{QStringLiteral("x"), QStringLiteral("({vec}).x")},
			{QStringLiteral("y"), QStringLiteral("({vec}).y")},
			{QStringLiteral("z"), QStringLiteral("({vec}).z")}
		}));

	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.vec3.add"), QStringLiteral("Vec3 Add"), QStringLiteral("Math/Vector"), kColorVector, tVec3, {}, {}, QStringLiteral("({a} + {b})")));
	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.vec3.sub"), QStringLiteral("Vec3 Subtract"), QStringLiteral("Math/Vector"), kColorVector, tVec3, {}, {}, QStringLiteral("({a} - {b})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.vec3.scale"),
		QStringLiteral("Vec3 Scale"),
		QStringLiteral("Math/Vector"),
		kColorVector,
		{
			PinDescriptor::dataIn(QStringLiteral("vec"), QStringLiteral("Vec3"), tVec3),
			PinDescriptor::dataIn(QStringLiteral("scale"), QStringLiteral("Scale"), tDouble, 1.0),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tVec3)
		},
		QStringLiteral("({vec} * (Scalar)({scale}))")));

	catalog.registerNode(makeMultiOutExprNode(
		QStringLiteral("core.vec3.length_norm"),
		QStringLiteral("Vec3 Length & Normalize"),
		QStringLiteral("Math/Vector"),
		kColorVector,
		{
			PinDescriptor::dataIn(QStringLiteral("vec"), QStringLiteral("Vec3"), tVec3),
			PinDescriptor::dataOut(QStringLiteral("length"), QStringLiteral("Length"), tDouble),
			PinDescriptor::dataOut(QStringLiteral("normalized"), QStringLiteral("Normalized"), tVec3)
		},
		{
			{QStringLiteral("length"), QStringLiteral("({vec}).Length")},
			{QStringLiteral("normalized"), QStringLiteral("(({vec}).Length2 > MathLib.EPSILON ? ({vec}).Normalized : Vec3.ZERO)")}
		}));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.vec3.distance"),
		QStringLiteral("Vec3 Distance"),
		QStringLiteral("Math/Vector"),
		kColorVector,
		{
			PinDescriptor::dataIn(QStringLiteral("a"), QStringLiteral("A"), tVec3),
			PinDescriptor::dataIn(QStringLiteral("b"), QStringLiteral("B"), tVec3),
			PinDescriptor::dataOut(QStringLiteral("distance"), QStringLiteral("Distance"), tDouble)
		},
		QStringLiteral("(MathLib.Length({b} - {a}))")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.vec3.dot"),
		QStringLiteral("Vec3 Dot"),
		QStringLiteral("Math/Vector"),
		kColorVector,
		{
			PinDescriptor::dataIn(QStringLiteral("a"), QStringLiteral("A"), tVec3),
			PinDescriptor::dataIn(QStringLiteral("b"), QStringLiteral("B"), tVec3),
			PinDescriptor::dataOut(QStringLiteral("dot"), QStringLiteral("Dot"), tDouble)
		},
		QStringLiteral("MathLib.Dot({a}, {b})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.vec3.cross"),
		QStringLiteral("Vec3 Cross"),
		QStringLiteral("Math/Vector"),
		kColorVector,
		{
			PinDescriptor::dataIn(QStringLiteral("a"), QStringLiteral("A"), tVec3),
			PinDescriptor::dataIn(QStringLiteral("b"), QStringLiteral("B"), tVec3),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tVec3)
		},
		QStringLiteral("MathLib.Cross({a}, {b})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.vec3.lerp"),
		QStringLiteral("Vec3 Lerp"),
		QStringLiteral("Math/Vector"),
		kColorVector,
		{
			PinDescriptor::dataIn(QStringLiteral("a"), QStringLiteral("A"), tVec3),
			PinDescriptor::dataIn(QStringLiteral("b"), QStringLiteral("B"), tVec3),
			PinDescriptor::dataIn(QStringLiteral("t"), QStringLiteral("Alpha"), tDouble, 0.5),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tVec3)
		},
		QStringLiteral("MathLib.Lerp({a}, {b}, {t})")));
}

void registerLogicAndStringNodes(NodeCatalog &catalog)
{
	const QString tBool = QStringLiteral("core.bool");
	const QString tFloat = QStringLiteral("core.float");
	const QString tInt = QStringLiteral("core.int");
	const QString tString = QStringLiteral("core.string");

	QJsonObject cmpFloatProps;
	cmpFloatProps[QStringLiteral("op")] = QStringLiteral(">");
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.logic.compare_float"),
		QStringLiteral("Compare (Float)"),
		QStringLiteral("Logic"),
		kColorLogic,
		true,
		false,
		{
			PinDescriptor::dataIn(QStringLiteral("a"), QStringLiteral("A"), tFloat, 0.0),
			PinDescriptor::dataIn(QStringLiteral("b"), QStringLiteral("B"), tFloat, 0.0),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tBool)
		},
		cmpFloatProps));

	QJsonObject cmpIntProps;
	cmpIntProps[QStringLiteral("op")] = QStringLiteral("==");
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.logic.compare_int"),
		QStringLiteral("Compare (Int)"),
		QStringLiteral("Logic"),
		kColorLogic,
		true,
		false,
		{
			PinDescriptor::dataIn(QStringLiteral("a"), QStringLiteral("A"), tInt, 0),
			PinDescriptor::dataIn(QStringLiteral("b"), QStringLiteral("B"), tInt, 0),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tBool)
		},
		cmpIntProps));

	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.logic.and"), QStringLiteral("AND"), QStringLiteral("Logic"), kColorLogic, tBool, false, false, QStringLiteral("({a} && {b})")));
	catalog.registerNode(makeBinaryExpr(QStringLiteral("core.logic.or"), QStringLiteral("OR"), QStringLiteral("Logic"), kColorLogic, tBool, false, false, QStringLiteral("({a} || {b})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.logic.not"),
		QStringLiteral("NOT"),
		QStringLiteral("Logic"),
		kColorLogic,
		{
			PinDescriptor::dataIn(QStringLiteral("a"), QStringLiteral("In"), tBool, false),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Out"), tBool)
		},
		QStringLiteral("(!({a}))")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.logic.is_valid"),
		QStringLiteral("Is Valid?"),
		QStringLiteral("Logic"),
		kColorLogic,
		true,
		false,
		{
			PinDescriptor::dataIn(QStringLiteral("object"), QStringLiteral("Input Object"), QStringLiteral("core.any")),
			PinDescriptor::dataOut(QStringLiteral("valid"), QStringLiteral("Is Valid"), tBool)
		},
		{},
		QStringLiteral("Returns true if the object, Node, or Component reference is non-null and not deleted.")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.logic.select_float"),
		QStringLiteral("Select (Float)"),
		QStringLiteral("Logic"),
		kColorLogic,
		{
			PinDescriptor::dataIn(QStringLiteral("condition"), QStringLiteral("Pick A"), tBool, false),
			PinDescriptor::dataIn(QStringLiteral("a"), QStringLiteral("A"), tFloat, 1.0),
			PinDescriptor::dataIn(QStringLiteral("b"), QStringLiteral("B"), tFloat, 0.0),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tFloat)
		},
		QStringLiteral("(({condition}) ? ({a}) : ({b}))")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.string.concat"),
		QStringLiteral("String Concat"),
		QStringLiteral("String"),
		kColorString,
		{
			PinDescriptor::dataIn(QStringLiteral("a"), QStringLiteral("A"), tString, QString()),
			PinDescriptor::dataIn(QStringLiteral("separator"), QStringLiteral("Separator"), tString, QString()),
			PinDescriptor::dataIn(QStringLiteral("b"), QStringLiteral("B"), tString, QString()),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tString)
		},
		QStringLiteral("string.Concat({a}, {separator}, {b})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("core.string.to_string"),
		QStringLiteral("To String"),
		QStringLiteral("String"),
		kColorString,
		{
			PinDescriptor::dataIn(QStringLiteral("value"), QStringLiteral("Value"), QStringLiteral("core.any")),
			PinDescriptor::dataOut(QStringLiteral("result"), QStringLiteral("Result"), tString)
		},
		QStringLiteral("({value}).ToString()")));
}

void registerUnigineNodes(NodeCatalog &catalog)
{
	const QString tNode = QStringLiteral("unigine.node");
	const QString tVec3 = QStringLiteral("unigine.vec3");
	const QString tFloat = QStringLiteral("core.float");
	const QString tBool = QStringLiteral("core.bool");
	const QString tString = QStringLiteral("core.string");
	const QString tKey = QStringLiteral("unigine.input_key");
	const QJsonValue selfDefault = QStringLiteral("__self_node");

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.self_node"),
		QStringLiteral("Self Node"),
		QStringLiteral("UNIGINE/Node"),
		kColorUnigine,
		{PinDescriptor::dataOut(QStringLiteral("node"), QStringLiteral("Node"), tNode)},
		QStringLiteral("node")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.game.ifps"),
		QStringLiteral("Get Delta Time (IFps)"),
		QStringLiteral("UNIGINE/Game"),
		kColorUnigine,
		{PinDescriptor::dataOut(QStringLiteral("ifps"), QStringLiteral("IFps"), tFloat)},
		QStringLiteral("Game.IFps")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.game.time"),
		QStringLiteral("Get Game Time"),
		QStringLiteral("UNIGINE/Game"),
		kColorUnigine,
		{PinDescriptor::dataOut(QStringLiteral("time"), QStringLiteral("Time"), tFloat)},
		QStringLiteral("Game.Time")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.game.scale"),
		QStringLiteral("Get Time Scale"),
		QStringLiteral("UNIGINE/Game"),
		kColorUnigine,
		{PinDescriptor::dataOut(QStringLiteral("scale"), QStringLiteral("Scale"), tFloat)},
		QStringLiteral("Game.Scale")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.input.is_key_pressed"),
		QStringLiteral("Is Key Pressed"),
		QStringLiteral("UNIGINE/Input"),
		kColorUnigine,
		{
			PinDescriptor::dataIn(QStringLiteral("key"), QStringLiteral("Key"), tKey, QStringLiteral("SPACE")),
			PinDescriptor::dataOut(QStringLiteral("pressed"), QStringLiteral("Pressed"), tBool)
		},
		QStringLiteral("Input.IsKeyPressed({key})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.input.is_key_down"),
		QStringLiteral("Is Key Down"),
		QStringLiteral("UNIGINE/Input"),
		kColorUnigine,
		{
			PinDescriptor::dataIn(QStringLiteral("key"), QStringLiteral("Key"), tKey, QStringLiteral("SPACE")),
			PinDescriptor::dataOut(QStringLiteral("down"), QStringLiteral("Down"), tBool)
		},
		QStringLiteral("Input.IsKeyDown({key})")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.input.is_key_up"),
		QStringLiteral("Is Key Up"),
		QStringLiteral("UNIGINE/Input"),
		kColorUnigine,
		{
			PinDescriptor::dataIn(QStringLiteral("key"), QStringLiteral("Key"), tKey, QStringLiteral("SPACE")),
			PinDescriptor::dataOut(QStringLiteral("up"), QStringLiteral("Up"), tBool)
		},
		QStringLiteral("Input.IsKeyUp({key})")));

	catalog.registerNode(makeStmtNode(
		QStringLiteral("unigine.world.get_node_by_name"),
		QStringLiteral("Get Node By Name"),
		QStringLiteral("UNIGINE/World"),
		kColorUnigine,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("name"), QStringLiteral("Name"), tString, QString()),
			PinDescriptor::execOut(),
			PinDescriptor::dataOut(QStringLiteral("node"), QStringLiteral("Node"), tNode)
		},
		QStringLiteral("Node {out:node} = World.GetNodeByName({name});")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.node.get_world_position"),
		QStringLiteral("Get World Position"),
		QStringLiteral("UNIGINE/Node"),
		kColorUnigine,
		{
			PinDescriptor::dataIn(QStringLiteral("target"), QStringLiteral("Target"), tNode, selfDefault),
			PinDescriptor::dataOut(QStringLiteral("position"), QStringLiteral("Position"), tVec3)
		},
		QStringLiteral("({target}).WorldPosition")));

	catalog.registerNode(makeStmtNode(
		QStringLiteral("unigine.node.set_world_position"),
		QStringLiteral("Set World Position"),
		QStringLiteral("UNIGINE/Node"),
		kColorUnigine,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("target"), QStringLiteral("Target"), tNode, selfDefault),
			PinDescriptor::dataIn(QStringLiteral("position"), QStringLiteral("Position"), tVec3),
			PinDescriptor::execOut()
		},
		QStringLiteral("({target}).WorldPosition = {position};")));

	catalog.registerNode(makeStmtNode(
		QStringLiteral("unigine.node.world_translate"),
		QStringLiteral("World Translate"),
		QStringLiteral("UNIGINE/Node"),
		kColorUnigine,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("target"), QStringLiteral("Target"), tNode, selfDefault),
			PinDescriptor::dataIn(QStringLiteral("delta"), QStringLiteral("Delta"), tVec3),
			PinDescriptor::execOut()
		},
		QStringLiteral("({target}).WorldTranslate({delta});")));

	catalog.registerNode(makeStmtNode(
		QStringLiteral("unigine.node.world_rotate"),
		QStringLiteral("World Rotate (Deg)"),
		QStringLiteral("UNIGINE/Node"),
		kColorUnigine,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("target"), QStringLiteral("Target"), tNode, selfDefault),
			PinDescriptor::dataIn(QStringLiteral("angles"), QStringLiteral("Angles (Deg)"), tVec3),
			PinDescriptor::execOut()
		},
		QStringLiteral("({target}).WorldRotate(new vec3((float)({angles}).x, (float)({angles}).y, (float)({angles}).z));")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.node.get_scale"),
		QStringLiteral("Get Scale"),
		QStringLiteral("UNIGINE/Node"),
		kColorUnigine,
		{
			PinDescriptor::dataIn(QStringLiteral("target"), QStringLiteral("Target"), tNode, selfDefault),
			PinDescriptor::dataOut(QStringLiteral("scale"), QStringLiteral("Scale"), tVec3)
		},
		QStringLiteral("new Vec3(({target}).Scale)")));

	catalog.registerNode(makeStmtNode(
		QStringLiteral("unigine.node.set_scale"),
		QStringLiteral("Set Scale"),
		QStringLiteral("UNIGINE/Node"),
		kColorUnigine,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("target"), QStringLiteral("Target"), tNode, selfDefault),
			PinDescriptor::dataIn(QStringLiteral("scale"), QStringLiteral("Scale"), tVec3),
			PinDescriptor::execOut()
		},
		QStringLiteral("({target}).Scale = new vec3((float)({scale}).x, (float)({scale}).y, (float)({scale}).z);")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.node.get_enabled"),
		QStringLiteral("Get Enabled"),
		QStringLiteral("UNIGINE/Node"),
		kColorUnigine,
		{
			PinDescriptor::dataIn(QStringLiteral("target"), QStringLiteral("Target"), tNode, selfDefault),
			PinDescriptor::dataOut(QStringLiteral("enabled"), QStringLiteral("Enabled"), tBool)
		},
		QStringLiteral("({target}).Enabled")));

	catalog.registerNode(makeStmtNode(
		QStringLiteral("unigine.node.set_enabled"),
		QStringLiteral("Set Enabled"),
		QStringLiteral("UNIGINE/Node"),
		kColorUnigine,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("target"), QStringLiteral("Target"), tNode, selfDefault),
			PinDescriptor::dataIn(QStringLiteral("enabled"), QStringLiteral("Enabled"), tBool, true),
			PinDescriptor::execOut()
		},
		QStringLiteral("({target}).Enabled = {enabled};")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.node.get_name"),
		QStringLiteral("Get Node Name"),
		QStringLiteral("UNIGINE/Node"),
		kColorUnigine,
		{
			PinDescriptor::dataIn(QStringLiteral("target"), QStringLiteral("Target"), tNode, selfDefault),
			PinDescriptor::dataOut(QStringLiteral("name"), QStringLiteral("Name"), tString)
		},
		QStringLiteral("({target}).Name")));

	catalog.registerNode(makeExprNode(
		QStringLiteral("unigine.component.get_by_name"),
		QStringLiteral("Get Component By Name"),
		QStringLiteral("UNIGINE/Node"),
		kColorUnigine,
		{
			PinDescriptor::dataIn(QStringLiteral("target"), QStringLiteral("Target"), tNode, selfDefault),
			PinDescriptor::dataIn(QStringLiteral("name"), QStringLiteral("Class Name"), tString, QString()),
			PinDescriptor::dataOut(QStringLiteral("component"), QStringLiteral("Component"), QStringLiteral("unigine.component"))
		},
		QStringLiteral("ComponentSystem.GetComponent({target}, {name})"),
		QStringLiteral("Gets the component of the specified C# class name attached to the target Node.")));

	catalog.registerNode(makeStmtNode(
		QStringLiteral("unigine.debug.log_message"),
		QStringLiteral("Log Message"),
		QStringLiteral("UNIGINE/Debug"),
		kColorDebug,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("message"), QStringLiteral("Message"), tString, QString()),
			PinDescriptor::execOut()
		},
		QStringLiteral("Log.MessageLine({message});")));
}

void registerFunctionNodes(NodeCatalog &catalog)
{
	const QString kColorFuncHeader = QStringLiteral("#6C528A");

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.func.entry"),
		QStringLiteral("Function Entry"),
		QStringLiteral("Functions"),
		kColorFuncHeader,
		false,
		false,
		{},
		{},
		QStringLiteral("Entry point for a user-defined Blueprint function.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.func.return"),
		QStringLiteral("Return"),
		QStringLiteral("Functions"),
		kColorFuncHeader,
		false,
		false,
		{PinDescriptor::execIn()},
		{},
		QStringLiteral("Returns from the current user-defined Blueprint function with its output parameters.")));

	QJsonObject callProps;
	callProps[QStringLiteral("graphId")] = QString();
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.func.call"),
		QStringLiteral("Call Function"),
		QStringLiteral("Functions"),
		kColorMath,
		false,
		false,
		{},
		callProps,
		QStringLiteral("Invokes a user-defined Blueprint function defined on this component.")));
}

void registerTimeNodes(NodeCatalog &catalog)
{
	const QString tFloat = QStringLiteral("core.float");
	const QString tBool = QStringLiteral("core.bool");
	const QString tString = QStringLiteral("core.string");

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.time.delay"),
		QStringLiteral("Delay"),
		QStringLiteral("Time"),
		kColorTime,
		false,
		false,
		{
			PinDescriptor::execIn(QStringLiteral("exec"), QStringLiteral("Exec")),
			PinDescriptor::execIn(QStringLiteral("cancel"), QStringLiteral("Cancel")),
			PinDescriptor::dataIn(QStringLiteral("duration"), QStringLiteral("Duration (s)"), tFloat, 1.0),
			PinDescriptor::execOut(QStringLiteral("completed"), QStringLiteral("Completed"))
		},
		{},
		QStringLiteral("Performs a latent delay driven by Game.IFps, ignoring triggers while already running.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.time.retriggerable_delay"),
		QStringLiteral("Retriggerable Delay"),
		QStringLiteral("Time"),
		kColorTime,
		false,
		false,
		{
			PinDescriptor::execIn(QStringLiteral("exec"), QStringLiteral("Exec")),
			PinDescriptor::execIn(QStringLiteral("cancel"), QStringLiteral("Cancel")),
			PinDescriptor::dataIn(QStringLiteral("duration"), QStringLiteral("Duration (s)"), tFloat, 1.0),
			PinDescriptor::execOut(QStringLiteral("completed"), QStringLiteral("Completed"))
		},
		{},
		QStringLiteral("Performs a latent delay driven by Game.IFps, resetting the timer on each trigger.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.time.set_timer"),
		QStringLiteral("Set Timer"),
		QStringLiteral("Time"),
		kColorTime,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("name"), QStringLiteral("Timer Name"), tString, QStringLiteral("MyTimer")),
			PinDescriptor::dataIn(QStringLiteral("interval"), QStringLiteral("Interval (s)"), tFloat, 1.0),
			PinDescriptor::dataIn(QStringLiteral("looping"), QStringLiteral("Looping"), tBool, true),
			PinDescriptor::execOut(QStringLiteral("exec"), QStringLiteral("Exec")),
			PinDescriptor::execOut(QStringLiteral("on_tick"), QStringLiteral("On Tick"))
		},
		{},
		QStringLiteral("Starts or replaces a named timer driven by Game.IFps.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.time.clear_timer"),
		QStringLiteral("Clear Timer"),
		QStringLiteral("Time"),
		kColorTime,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("name"), QStringLiteral("Timer Name"), tString, QStringLiteral("MyTimer")),
			PinDescriptor::execOut()
		},
		{},
		QStringLiteral("Stops and removes a named timer.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.time.is_timer_active"),
		QStringLiteral("Is Timer Active"),
		QStringLiteral("Time"),
		kColorTime,
		true,
		false,
		{
			PinDescriptor::dataIn(QStringLiteral("name"), QStringLiteral("Timer Name"), tString, QStringLiteral("MyTimer")),
			PinDescriptor::dataOut(QStringLiteral("active"), QStringLiteral("Active"), tBool)
		},
		{},
		QStringLiteral("Returns true if a named timer is currently running.")));
}

void registerArrayNodes(NodeCatalog &catalog)
{
	const QString tAny = QStringLiteral("core.any");
	const QString tArrAny = QStringLiteral("array<core.any>");
	const QString tInt = QStringLiteral("core.int");
	const QString tBool = QStringLiteral("core.bool");

	QJsonObject baseArrProps;
	baseArrProps[QStringLiteral("elementTypeId")] = QString();

	QJsonObject makeProps = baseArrProps;
	makeProps[QStringLiteral("itemCount")] = 2;
	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.array.make"),
		QStringLiteral("Make Array"),
		QStringLiteral("Arrays"),
		kColorArray,
		true,
		false,
		{
			PinDescriptor::dataIn(QStringLiteral("elem_0"), QStringLiteral("[0]"), tAny),
			PinDescriptor::dataIn(QStringLiteral("elem_1"), QStringLiteral("[1]"), tAny),
			PinDescriptor::dataOut(QStringLiteral("array"), QStringLiteral("Array"), tArrAny)
		},
		makeProps,
		QStringLiteral("Creates a List<T> containing the connected input elements (element type & item count editable in Inspector).")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.array.for_each"),
		QStringLiteral("For Each Loop"),
		QStringLiteral("Arrays"),
		kColorFlow,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::execIn(QStringLiteral("break"), QStringLiteral("Break")),
			PinDescriptor::dataIn(QStringLiteral("array"), QStringLiteral("Array"), tArrAny),
			PinDescriptor::execOut(QStringLiteral("body"), QStringLiteral("Loop Body")),
			PinDescriptor::dataOut(QStringLiteral("element"), QStringLiteral("Array Element"), tAny),
			PinDescriptor::dataOut(QStringLiteral("index"), QStringLiteral("Array Index"), tInt),
			PinDescriptor::execOut(QStringLiteral("completed"), QStringLiteral("Completed"))
		},
		baseArrProps,
		QStringLiteral("Iterates over every element in a List<T>. Trigger Break from inside Loop Body to exit early.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.array.length"),
		QStringLiteral("Array Length"),
		QStringLiteral("Arrays"),
		kColorArray,
		true,
		false,
		{
			PinDescriptor::dataIn(QStringLiteral("array"), QStringLiteral("Array"), tArrAny),
			PinDescriptor::dataOut(QStringLiteral("length"), QStringLiteral("Length"), tInt)
		},
		baseArrProps,
		QStringLiteral("Returns the number of elements in the array (0 if null).")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.array.get"),
		QStringLiteral("Array Get"),
		QStringLiteral("Arrays"),
		kColorArray,
		true,
		false,
		{
			PinDescriptor::dataIn(QStringLiteral("array"), QStringLiteral("Array"), tArrAny),
			PinDescriptor::dataIn(QStringLiteral("index"), QStringLiteral("Index"), tInt, 0),
			PinDescriptor::dataOut(QStringLiteral("item"), QStringLiteral("Item"), tAny)
		},
		baseArrProps,
		QStringLiteral("Safely reads the element at Index (returns default if null or out of range).")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.array.set"),
		QStringLiteral("Array Set"),
		QStringLiteral("Arrays"),
		kColorArray,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("array"), QStringLiteral("Array"), tArrAny),
			PinDescriptor::dataIn(QStringLiteral("index"), QStringLiteral("Index"), tInt, 0),
			PinDescriptor::dataIn(QStringLiteral("item"), QStringLiteral("Item"), tAny),
			PinDescriptor::execOut()
		},
		baseArrProps,
		QStringLiteral("Replaces the element at Index if within bounds.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.array.add"),
		QStringLiteral("Array Add"),
		QStringLiteral("Arrays"),
		kColorArray,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("array"), QStringLiteral("Array"), tArrAny),
			PinDescriptor::dataIn(QStringLiteral("item"), QStringLiteral("Item"), tAny),
			PinDescriptor::execOut(),
			PinDescriptor::dataOut(QStringLiteral("index"), QStringLiteral("Index"), tInt)
		},
		baseArrProps,
		QStringLiteral("Appends an item to the end of the array and outputs its index.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.array.remove_at"),
		QStringLiteral("Array Remove Index"),
		QStringLiteral("Arrays"),
		kColorArray,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("array"), QStringLiteral("Array"), tArrAny),
			PinDescriptor::dataIn(QStringLiteral("index"), QStringLiteral("Index"), tInt, 0),
			PinDescriptor::execOut()
		},
		baseArrProps,
		QStringLiteral("Removes the element at Index if within bounds.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.array.remove_item"),
		QStringLiteral("Array Remove Item"),
		QStringLiteral("Arrays"),
		kColorArray,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("array"), QStringLiteral("Array"), tArrAny),
			PinDescriptor::dataIn(QStringLiteral("item"), QStringLiteral("Item"), tAny),
			PinDescriptor::execOut(),
			PinDescriptor::dataOut(QStringLiteral("removed"), QStringLiteral("Removed"), tBool)
		},
		baseArrProps,
		QStringLiteral("Removes the first matching item from the array.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.array.contains"),
		QStringLiteral("Array Contains"),
		QStringLiteral("Arrays"),
		kColorArray,
		true,
		false,
		{
			PinDescriptor::dataIn(QStringLiteral("array"), QStringLiteral("Array"), tArrAny),
			PinDescriptor::dataIn(QStringLiteral("item"), QStringLiteral("Item"), tAny),
			PinDescriptor::dataOut(QStringLiteral("found"), QStringLiteral("Found"), tBool)
		},
		baseArrProps,
		QStringLiteral("Returns true if the array contains the given item.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.array.find"),
		QStringLiteral("Array Find"),
		QStringLiteral("Arrays"),
		kColorArray,
		true,
		false,
		{
			PinDescriptor::dataIn(QStringLiteral("array"), QStringLiteral("Array"), tArrAny),
			PinDescriptor::dataIn(QStringLiteral("item"), QStringLiteral("Item"), tAny),
			PinDescriptor::dataOut(QStringLiteral("index"), QStringLiteral("Index"), tInt)
		},
		baseArrProps,
		QStringLiteral("Returns the index of the first matching item, or -1 if not found.")));

	catalog.registerNode(makeEmitterNode(
		QStringLiteral("core.array.clear"),
		QStringLiteral("Array Clear"),
		QStringLiteral("Arrays"),
		kColorArray,
		false,
		false,
		{
			PinDescriptor::execIn(),
			PinDescriptor::dataIn(QStringLiteral("array"), QStringLiteral("Array"), tArrAny),
			PinDescriptor::execOut()
		},
		baseArrProps,
		QStringLiteral("Removes all elements from the array.")));
}

} // namespace

void registerCoreNodes(NodeCatalog &catalog)
{
	registerEventNodes(catalog);
	registerFlowNodes(catalog);
	registerVariableNodes(catalog);
	registerFunctionNodes(catalog);
	registerTimeNodes(catalog);
	registerArrayNodes(catalog);
	registerMathAndVectorNodes(catalog);
	registerLogicAndStringNodes(catalog);
	registerUnigineNodes(catalog);
}

} // namespace LogicGraph::Core
