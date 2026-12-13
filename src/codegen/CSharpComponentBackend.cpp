#include "CSharpComponentBackend.h"

#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <queue>
#include <unordered_set>
#include <utility>
#include <vector>

namespace LogicGraph::Codegen
{

namespace
{

bool isValidCSharpIdentifier(const QString &name)
{
	static const QRegularExpression identRe(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
	return identRe.match(name).hasMatch();
}

QString escapeCSharpAttributeString(const QString &raw)
{
	QString out;
	out.reserve(raw.size() + 2);
	out += QLatin1Char('"');
	for (const QChar c : raw)
	{
		switch (c.unicode())
		{
		case '\\':
			out += QStringLiteral("\\\\");
			break;
		case '"':
			out += QStringLiteral("\\\"");
			break;
		case '\n':
			out += QStringLiteral("\\n");
			break;
		case '\r':
			out += QStringLiteral("\\r");
			break;
		case '\t':
			out += QStringLiteral("\\t");
			break;
		default:
			out += c;
			break;
		}
	}
	out += QLatin1Char('"');
	return out;
}

const Core::PinDescriptor *findResolvedPin(
	const std::vector<Core::PinDescriptor> &pins,
	const QString &pinId,
	Core::PinDirection dir)
{
	for (const Core::PinDescriptor &p : pins)
	{
		if (p.direction == dir && p.id == pinId)
			return &p;
	}
	return nullptr;
}

QString firstExecOutPinId(const std::vector<Core::PinDescriptor> &pins)
{
	for (const Core::PinDescriptor &p : pins)
	{
		if (p.direction == Core::PinDirection::Out && p.kind == Core::PinKind::Exec)
			return p.id;
	}
	return {};
}

QString makeLocalPinVarName(quint64 nodeId, const QString &pinId)
{
	QString safePin = pinId;
	safePin.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]")), QStringLiteral("_"));
	return QStringLiteral("_n%1_%2").arg(nodeId).arg(safePin);
}

QString sanitizeAccessModifier(const QString &raw)
{
	const QString trimmed = raw.trimmed().toLower();
	if (trimmed == QStringLiteral("public") || trimmed == QStringLiteral("protected"))
		return trimmed;
	return QStringLiteral("private");
}

bool isNodeInstancePure(
	const Core::BlueprintDocument &doc,
	const Core::NodeInstance &node,
	const Core::NodeDescriptor &desc)
{
	if (node.descriptorId == QStringLiteral("core.func.call"))
	{
		const QString ref = node.properties.value(QStringLiteral("graphId")).toString();
		if (const Core::FunctionGraph *target = doc.findGraph(ref))
			return target->isPure;
	}
	return desc.isPure;
}

class CompilerSession final : public CSharpEmitContext
{
public:
	CompilerSession(
		const Core::BlueprintDocument &doc,
		const Core::FunctionGraph &graph,
		const Core::TypeRegistry &types,
		const Core::NodeCatalog &catalog,
		const CSharpNodeEmitterRegistry &emitters,
		std::vector<CompileDiagnostic> &diagnostics,
		std::vector<std::pair<QString, QString>> &extraFields,
		QSet<QString> &emittedFieldKeys)
		: m_doc(doc)
		, m_graph(graph)
		, m_types(types)
		, m_catalog(catalog)
		, m_emitters(emitters)
		, m_diagnostics(diagnostics)
		, m_extraFields(extraFields)
		, m_emittedFieldKeys(emittedFieldKeys)
	{
		pushScope();
	}

	const Core::BlueprintDocument &document() const override { return m_doc; }
	const Core::FunctionGraph &graph() const override { return m_graph; }
	const Core::TypeRegistry &types() const override { return m_types; }
	const Core::NodeCatalog &catalog() const override { return m_catalog; }

	QString resolveInput(quint64 nodeId, const QString &pinId) override
	{
		const Core::NodeInstance *node = m_graph.findNode(nodeId);
		if (!node)
			return QStringLiteral("default");

		const auto pins = m_doc.resolveNodePins(*node, m_catalog, &m_graph);
		const Core::PinDescriptor *inPin = findResolvedPin(pins, pinId, Core::PinDirection::In);
		if (!inPin)
			return QStringLiteral("default");

		const auto incoming = m_graph.incomingWires(nodeId, pinId);
		if (incoming.empty())
		{
			const QJsonValue rawVal = node->pinDefaultValues.contains(pinId)
				? node->pinDefaultValues.value(pinId)
				: inPin->defaultValue;

			if (inPin->typeId == QStringLiteral("unigine.node") &&
				rawVal.toString() == QStringLiteral("__self_node"))
			{
				return QStringLiteral("node");
			}
			return m_types.formatLiteralCSharp(inPin->typeId, rawVal);
		}

		const Core::Wire *w = incoming.front();
		const Core::NodeInstance *srcNode = m_graph.findNode(w->fromNodeId);
		if (!srcNode)
			return QStringLiteral("default");

		const auto srcPins = m_doc.resolveNodePins(*srcNode, m_catalog, &m_graph);
		const Core::PinDescriptor *outPin = findResolvedPin(srcPins, w->fromPinId, Core::PinDirection::Out);
		const QString rawExpr = resolveOutput(w->fromNodeId, w->fromPinId);
		if (!outPin)
			return rawExpr;

		return m_types.formatCoercionCSharp(outPin->typeId, inPin->typeId, rawExpr);
	}

	void setScopedOutput(quint64 nodeId, const QString &pinId, const QString &expr) override
	{
		m_scopes.back().scopedOutputs[makePinKey(nodeId, pinId)] = expr;
	}

	void clearScopedOutput(quint64 nodeId, const QString &pinId) override
	{
		for (auto it = m_scopes.rbegin(); it != m_scopes.rend(); ++it)
			it->scopedOutputs.remove(makePinKey(nodeId, pinId));
	}

	void addLine(const QString &line) override
	{
		if (line.isEmpty())
		{
			m_lines.push_back(QString());
			return;
		}
		const QString indent(m_indentLevel, QLatin1Char('\t'));
		m_lines.push_back(indent + line);
	}

	void openBlock(const QString &header = {}) override
	{
		if (!header.isEmpty())
			addLine(header);
		addLine(QStringLiteral("{"));
		++m_indentLevel;
		pushScope();
	}

	void closeBlock() override
	{
		popScope();
		if (m_indentLevel > 0)
			--m_indentLevel;
		addLine(QStringLiteral("}"));
	}

	std::pair<quint64, QString> nextExecTarget(quint64 nodeId, const QString &outExecPinId) const override
	{
		if (outExecPinId.isEmpty())
			return {0, {}};
		const auto outs = m_graph.outgoingWires(nodeId, outExecPinId);
		if (outs.empty())
			return {0, {}};
		return {outs.front()->toNodeId, outs.front()->toPinId};
	}

	quint64 findMergeNode(quint64 nodeA, quint64 nodeB) const override
	{
		if (nodeA == 0 || nodeB == 0)
			return 0;

		const auto distA = collectReachableExecDistances(nodeA);
		const auto distB = collectReachableExecDistances(nodeB);

		quint64 bestNode = 0;
		int bestTotalDist = std::numeric_limits<int>::max();
		int bestDistA = std::numeric_limits<int>::max();

		for (const auto &[id, dA] : distA)
		{
			const auto itB = distB.find(id);
			if (itB == distB.end())
				continue;
			const int total = dA + itB->second;
			if (total < bestTotalDist || (total == bestTotalDist && dA < bestDistA))
			{
				bestTotalDist = total;
				bestDistA = dA;
				bestNode = id;
			}
		}
		return bestNode;
	}

	void emitFromExecPin(quint64 nodeId, const QString &outExecPinId, quint64 stopAtNodeId = 0) override
	{
		const auto [nextId, nextPin] = nextExecTarget(nodeId, outExecPinId);
		if (nextId != 0)
			emitSubChain(nextId, nextPin, stopAtNodeId);
	}

	void emitSubChain(quint64 startNodeId, const QString &startInPinId, quint64 stopAtNodeId = 0) override
	{
		quint64 curId = startNodeId;
		QString curInPin = startInPinId;
		std::unordered_set<quint64> chainVisited;

		while (curId != 0 && curId != stopAtNodeId)
		{
			if (chainVisited.count(curId))
			{
				addDiagnostic(
					DiagnosticSeverity::Warning,
					curId,
					QStringLiteral("Execution cycle detected at node #%1; stopping chain.").arg(curId));
				break;
			}
			chainVisited.insert(curId);

			const Core::NodeInstance *node = m_graph.findNode(curId);
			if (!node)
				break;

			const Core::NodeDescriptor *desc = m_catalog.findNode(node->descriptorId);
			if (!desc)
			{
				addDiagnostic(
					DiagnosticSeverity::Error,
					curId,
					QStringLiteral("Unknown node descriptor '%1'").arg(node->descriptorId));
				break;
			}

			if (desc->binding.kind == QStringLiteral("emitter"))
			{
				if (isNodeInstancePure(m_doc, *node, *desc))
				{
					addDiagnostic(
						DiagnosticSeverity::Error,
						curId,
						QStringLiteral("Pure node '%1' cannot be executed in an exec flow.").arg(desc->title));
					break;
				}
				const auto *fn = m_emitters.findExecEmitter(desc->id);
				if (!fn)
				{
					addDiagnostic(
						DiagnosticSeverity::Error,
						curId,
						QStringLiteral("No C# exec emitter registered for '%1'").arg(desc->id));
					break;
				}
				bool continueLinear = true;
				if (!(*fn)(*this, *node, *desc, curInPin, stopAtNodeId, continueLinear))
					break;
				if (!continueLinear)
					break;

				const auto pins = m_doc.resolveNodePins(*node, m_catalog, &m_graph);
				const QString nextOutPin = firstExecOutPinId(pins);
				const auto [nextId, nextPin] = nextExecTarget(curId, nextOutPin);
				curId = nextId;
				curInPin = nextPin;
			}
			else if (desc->binding.kind == QStringLiteral("stmt"))
			{
				emitStatementNode(*node, *desc);
				const auto pins = m_doc.resolveNodePins(*node, m_catalog, &m_graph);
				const QString nextOutPin = firstExecOutPinId(pins);
				const auto [nextId, nextPin] = nextExecTarget(curId, nextOutPin);
				curId = nextId;
				curInPin = nextPin;
			}
			else
			{
				addDiagnostic(
					DiagnosticSeverity::Error,
					curId,
					QStringLiteral("Unsupported execution binding kind '%1' on node '%2'").arg(desc->binding.kind, desc->id));
				break;
			}
		}
	}

	void requireField(const QString &fieldKey, const QString &declarationLine) override
	{
		if (m_emittedFieldKeys.contains(fieldKey))
			return;
		m_emittedFieldKeys.insert(fieldKey);
		m_extraFields.push_back({fieldKey, declarationLine});
	}

	void addDiagnostic(DiagnosticSeverity severity, quint64 nodeId, const QString &message, const QString &pinId = {}) override
	{
		m_diagnostics.push_back(CompileDiagnostic{severity, nodeId, pinId, message, m_graph.id});
	}

	void setIndentLevel(int indent) { m_indentLevel = indent; }
	const QStringList &lines() const { return m_lines; }

private:
	struct ScopeFrame
	{
		QHash<QString, QString> scopedOutputs;
		QHash<QString, QString> hoistedPureVars;
	};

	static QString makePinKey(quint64 nodeId, const QString &pinId)
	{
		return QStringLiteral("%1:%2").arg(nodeId).arg(pinId);
	}

	void pushScope() { m_scopes.push_back(ScopeFrame{}); }
	void popScope()
	{
		if (m_scopes.size() > 1)
			m_scopes.pop_back();
	}

	QString lookupScopedOutput(quint64 nodeId, const QString &pinId) const
	{
		const QString key = makePinKey(nodeId, pinId);
		for (auto it = m_scopes.rbegin(); it != m_scopes.rend(); ++it)
		{
			if (it->scopedOutputs.contains(key))
				return it->scopedOutputs.value(key);
		}
		return {};
	}

	QString lookupHoistedPure(quint64 nodeId, const QString &pinId) const
	{
		const QString key = makePinKey(nodeId, pinId);
		for (auto it = m_scopes.rbegin(); it != m_scopes.rend(); ++it)
		{
			if (it->hoistedPureVars.contains(key))
				return it->hoistedPureVars.value(key);
		}
		return {};
	}

	QString resolveOutput(quint64 nodeId, const QString &outPinId)
	{
		const QString scoped = lookupScopedOutput(nodeId, outPinId);
		if (!scoped.isEmpty())
			return scoped;

		const QString hoisted = lookupHoistedPure(nodeId, outPinId);
		if (!hoisted.isEmpty())
			return hoisted;

		const Core::NodeInstance *node = m_graph.findNode(nodeId);
		if (!node)
			return QStringLiteral("default");

		const Core::NodeDescriptor *desc = m_catalog.findNode(node->descriptorId);
		if (!desc)
		{
			addDiagnostic(DiagnosticSeverity::Error, nodeId, QStringLiteral("Unknown node descriptor '%1'").arg(node->descriptorId));
			return QStringLiteral("default");
		}

		if (!isNodeInstancePure(m_doc, *node, *desc))
		{
			addDiagnostic(
				DiagnosticSeverity::Error,
				nodeId,
				QStringLiteral("Output pin '%1' of impure node '%2' is used outside its execution scope")
					.arg(outPinId, desc->title),
				outPinId);
			return QStringLiteral("default");
		}

		if (m_activePureEval.count(nodeId))
		{
			addDiagnostic(
				DiagnosticSeverity::Error,
				nodeId,
				QStringLiteral("Cycle detected in pure data flow at node '%1' (#%2)")
					.arg(desc->title)
					.arg(nodeId));
			return QStringLiteral("default");
		}

		m_activePureEval.insert(nodeId);
		QString expr;
		if (desc->binding.kind == QStringLiteral("emitter"))
		{
			if (const auto *fn = m_emitters.findPureEmitter(desc->id))
				expr = (*fn)(*this, *node, *desc, outPinId);
			else
				addDiagnostic(DiagnosticSeverity::Error, nodeId, QStringLiteral("No C# pure emitter registered for '%1'").arg(desc->id));
		}
		else if (desc->binding.kind == QStringLiteral("expr"))
		{
			expr = substituteInputPlaceholders(nodeId, desc->binding.templateText);
		}
		else if (desc->binding.kind == QStringLiteral("multi_out_expr"))
		{
			const QString tmpl = desc->binding.outputExpressions.value(outPinId);
			if (tmpl.isEmpty())
			{
				addDiagnostic(
					DiagnosticSeverity::Error,
					nodeId,
					QStringLiteral("Missing output expression for pin '%1' on '%2'").arg(outPinId, desc->id),
					outPinId);
			}
			else
			{
				expr = substituteInputPlaceholders(nodeId, tmpl);
			}
		}
		else
		{
			addDiagnostic(
				DiagnosticSeverity::Error,
				nodeId,
				QStringLiteral("Unsupported pure binding kind '%1' on '%2'").arg(desc->binding.kind, desc->id));
		}
		m_activePureEval.erase(nodeId);

		if (expr.isEmpty())
			return QStringLiteral("default");

		// Hoist pure node results with multiple consumers into a local variable (skip simple Get Variable, Function Entry, and Data Reroute)
		if (desc->id != QStringLiteral("core.var.get") &&
			desc->id != QStringLiteral("core.func.entry") &&
			desc->id != QStringLiteral("core.reroute.data"))
		{
			const size_t consumerCount = m_graph.outgoingWires(nodeId, outPinId).size();
			if (consumerCount > 1)
			{
				const QString varName = makeLocalPinVarName(nodeId, outPinId);
				addLine(QStringLiteral("var %1 = %2;").arg(varName, expr));
				m_scopes.back().hoistedPureVars.insert(makePinKey(nodeId, outPinId), varName);
				return varName;
			}
		}

		return expr;
	}

	QString substituteInputPlaceholders(quint64 nodeId, const QString &tmpl)
	{
		QString out = tmpl;
		static const QRegularExpression placeholderRe(QStringLiteral("\\{([A-Za-z0-9_]+)\\}"));
		QRegularExpressionMatchIterator it = placeholderRe.globalMatch(tmpl);

		QHash<QString, QString> resolvedCache;
		while (it.hasNext())
		{
			const QString pinId = it.next().captured(1);
			if (!resolvedCache.contains(pinId))
				resolvedCache.insert(pinId, resolveInput(nodeId, pinId));
		}

		for (auto kv = resolvedCache.cbegin(); kv != resolvedCache.cend(); ++kv)
			out.replace(QStringLiteral("{%1}").arg(kv.key()), kv.value());

		return out;
	}

	void emitStatementNode(const Core::NodeInstance &node, const Core::NodeDescriptor &desc)
	{
		QString stmt = desc.binding.templateText;

		// Resolve {out:pinId} declarations first and bind their local variables in scope
		static const QRegularExpression outPlaceholderRe(QStringLiteral("\\{out:([A-Za-z0-9_]+)\\}"));
		QHash<QString, QString> outVarNames;
		auto outIt = outPlaceholderRe.globalMatch(desc.binding.templateText);
		while (outIt.hasNext())
		{
			const QString pinId = outIt.next().captured(1);
			if (!outVarNames.contains(pinId))
			{
				const QString varName = makeLocalPinVarName(node.id, pinId);
				outVarNames.insert(pinId, varName);
				setScopedOutput(node.id, pinId, varName);
			}
		}

		stmt = substituteInputPlaceholders(node.id, stmt);
		for (auto kv = outVarNames.cbegin(); kv != outVarNames.cend(); ++kv)
			stmt.replace(QStringLiteral("{out:%1}").arg(kv.key()), kv.value());

		stmt = stmt.trimmed();
		if (!stmt.isEmpty())
		{
			if (!stmt.endsWith(QLatin1Char(';')) && !stmt.endsWith(QLatin1Char('}')))
				stmt += QLatin1Char(';');
			addLine(stmt);
		}
	}

	std::unordered_map<quint64, int> collectReachableExecDistances(quint64 startNodeId) const
	{
		std::unordered_map<quint64, int> dist;
		if (startNodeId == 0)
			return dist;

		std::queue<quint64> q;
		dist[startNodeId] = 0;
		q.push(startNodeId);

		while (!q.empty())
		{
			const quint64 u = q.front();
			q.pop();
			const int d = dist[u];

			const Core::NodeInstance *node = m_graph.findNode(u);
			if (!node)
				continue;
			const auto pins = m_doc.resolveNodePins(*node, m_catalog, &m_graph);
			for (const Core::PinDescriptor &p : pins)
			{
				if (p.direction != Core::PinDirection::Out || p.kind != Core::PinKind::Exec)
					continue;
				for (const Core::Wire *w : m_graph.outgoingWires(u, p.id))
				{
					if (w->toNodeId != 0 && !dist.count(w->toNodeId))
					{
						dist[w->toNodeId] = d + 1;
						q.push(w->toNodeId);
					}
				}
			}
		}
		return dist;
	}

	const Core::BlueprintDocument &m_doc;
	const Core::FunctionGraph &m_graph;
	const Core::TypeRegistry &m_types;
	const Core::NodeCatalog &m_catalog;
	const CSharpNodeEmitterRegistry &m_emitters;
	std::vector<CompileDiagnostic> &m_diagnostics;
	std::vector<std::pair<QString, QString>> &m_extraFields;
	QSet<QString> &m_emittedFieldKeys;
	std::vector<ScopeFrame> m_scopes;
	std::unordered_set<quint64> m_activePureEval;
	QStringList m_lines;
	int m_indentLevel = 0;
};

QString sanitizeCompareOperator(const QString &rawOp, const QString &fallback)
{
	static const QSet<QString> allowed = {
		QStringLiteral("=="),
		QStringLiteral("!="),
		QStringLiteral("<"),
		QStringLiteral("<="),
		QStringLiteral(">"),
		QStringLiteral(">=")
	};
	const QString trimmed = rawOp.trimmed();
	return allowed.contains(trimmed) ? trimmed : fallback;
}

void emitConditionalFork(
	CSharpEmitContext &ctx,
	const QString &condExpr,
	quint64 trueId,
	const QString &truePin,
	quint64 falseId,
	const QString &falsePin,
	quint64 stopAtNodeId)
{
	const quint64 mergeId = ctx.findMergeNode(trueId, falseId);
	const quint64 branchStopId = (mergeId != 0) ? mergeId : stopAtNodeId;
	const bool hasTrue = (trueId != 0 && trueId != branchStopId);
	const bool hasFalse = (falseId != 0 && falseId != branchStopId);

	if (hasTrue)
	{
		ctx.openBlock(QStringLiteral("if (%1)").arg(condExpr));
		ctx.emitSubChain(trueId, truePin, branchStopId);
		ctx.closeBlock();

		if (hasFalse)
		{
			ctx.openBlock(QStringLiteral("else"));
			ctx.emitSubChain(falseId, falsePin, branchStopId);
			ctx.closeBlock();
		}
	}
	else if (hasFalse)
	{
		ctx.openBlock(QStringLiteral("if (!(%1))").arg(condExpr));
		ctx.emitSubChain(falseId, falsePin, branchStopId);
		ctx.closeBlock();
	}

	if (mergeId != 0 && mergeId != stopAtNodeId)
		ctx.emitSubChain(mergeId, QStringLiteral("exec"), stopAtNodeId);
}

} // namespace

void CSharpNodeEmitterRegistry::registerExecEmitter(const QString &descriptorId, CSharpExecEmitterFn fn)
{
	m_execEmitters[descriptorId] = std::move(fn);
}

void CSharpNodeEmitterRegistry::registerPureEmitter(const QString &descriptorId, CSharpPureEmitterFn fn)
{
	m_pureEmitters[descriptorId] = std::move(fn);
}

const CSharpExecEmitterFn *CSharpNodeEmitterRegistry::findExecEmitter(const QString &descriptorId) const
{
	const auto it = m_execEmitters.find(descriptorId);
	return it != m_execEmitters.end() ? &it->second : nullptr;
}

const CSharpPureEmitterFn *CSharpNodeEmitterRegistry::findPureEmitter(const QString &descriptorId) const
{
	const auto it = m_pureEmitters.find(descriptorId);
	return it != m_pureEmitters.end() ? &it->second : nullptr;
}

CSharpNodeEmitterRegistry CSharpNodeEmitterRegistry::createDefault()
{
	CSharpNodeEmitterRegistry reg;
	registerDefaultCSharpEmitters(reg);
	return reg;
}

void registerDefaultCSharpEmitters(CSharpNodeEmitterRegistry &registry)
{
	// Entry point nodes (no-op when visited inside a chain)
	for (const char *eventId : {
			 "core.event.init",
			 "core.event.update",
			 "core.event.update_physics",
			 "core.event.post_update",
			 "core.event.shutdown",
			 "core.event.custom"})
	{
		registry.registerExecEmitter(
			QString::fromLatin1(eventId),
			[](CSharpEmitContext &, const Core::NodeInstance &, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
				outContinue = true;
				return true;
			});
	}

	// Branch (If / Else with diamond reconvergence)
	registry.registerExecEmitter(
		QStringLiteral("core.flow.branch"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64 stopAtNodeId, bool &outContinue) {
			const QString cond = ctx.resolveInput(node.id, QStringLiteral("condition"));
			const auto [trueId, truePin] = ctx.nextExecTarget(node.id, QStringLiteral("true"));
			const auto [falseId, falsePin] = ctx.nextExecTarget(node.id, QStringLiteral("false"));
			emitConditionalFork(ctx, cond, trueId, truePin, falseId, falsePin, stopAtNodeId);
			outContinue = false;
			return true;
		});

	// Sequence
	registry.registerExecEmitter(
		QStringLiteral("core.flow.sequence"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64 stopAtNodeId, bool &outContinue) {
			ctx.emitFromExecPin(node.id, QStringLiteral("then_0"), stopAtNodeId);
			ctx.emitFromExecPin(node.id, QStringLiteral("then_1"), stopAtNodeId);
			outContinue = false;
			return true;
		});

	// For Loop
	registry.registerExecEmitter(
		QStringLiteral("core.flow.for_loop"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64 stopAtNodeId, bool &outContinue) {
			const QString firstExpr = ctx.resolveInput(node.id, QStringLiteral("first"));
			const QString lastExpr = ctx.resolveInput(node.id, QStringLiteral("last"));
			const QString loopVar = QStringLiteral("_i_%1").arg(node.id);
			const QString lastVar = QStringLiteral("_last_%1").arg(node.id);

			ctx.addLine(QStringLiteral("int %1 = %2;").arg(lastVar, lastExpr));
			ctx.openBlock(QStringLiteral("for (int %1 = %2; %1 <= %3; %1++)").arg(loopVar, firstExpr, lastVar));
			ctx.setScopedOutput(node.id, QStringLiteral("index"), loopVar);
			ctx.emitFromExecPin(node.id, QStringLiteral("body"), stopAtNodeId);
			ctx.closeBlock();

			outContinue = false;
			ctx.emitFromExecPin(node.id, QStringLiteral("completed"), stopAtNodeId);
			return true;
		});

	// While Loop
	registry.registerExecEmitter(
		QStringLiteral("core.flow.while_loop"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64 stopAtNodeId, bool &outContinue) {
			const QString condExpr = ctx.resolveInput(node.id, QStringLiteral("condition"));
			ctx.openBlock(QStringLiteral("while (%1)").arg(condExpr));
			ctx.emitFromExecPin(node.id, QStringLiteral("body"), stopAtNodeId);
			ctx.closeBlock();

			outContinue = false;
			ctx.emitFromExecPin(node.id, QStringLiteral("completed"), stopAtNodeId);
			return true;
		});

	// Do Once
	registry.registerExecEmitter(
		QStringLiteral("core.flow.do_once"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &enteredPinId, quint64 stopAtNodeId, bool &outContinue) {
			const QString fieldName = QStringLiteral("_doOnce_%1").arg(node.id);
			ctx.requireField(fieldName, QStringLiteral("private bool %1 = false;").arg(fieldName));

			if (enteredPinId == QStringLiteral("reset"))
			{
				ctx.addLine(QStringLiteral("%1 = false;").arg(fieldName));
				outContinue = false;
				return true;
			}

			ctx.openBlock(QStringLiteral("if (!%1)").arg(fieldName));
			ctx.addLine(QStringLiteral("%1 = true;").arg(fieldName));
			ctx.emitFromExecPin(node.id, QStringLiteral("completed"), stopAtNodeId);
			ctx.closeBlock();

			outContinue = false;
			return true;
		});

	// Flip Flop
	registry.registerExecEmitter(
		QStringLiteral("core.flow.flip_flop"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64 stopAtNodeId, bool &outContinue) {
			const QString fieldName = QStringLiteral("_flipFlop_%1").arg(node.id);
			const QString localIsA = QStringLiteral("_flipFlop_%1_isA").arg(node.id);
			ctx.requireField(fieldName, QStringLiteral("private bool %1 = true;").arg(fieldName));

			ctx.addLine(QStringLiteral("bool %1 = %2;").arg(localIsA, fieldName));
			ctx.addLine(QStringLiteral("%1 = !%1;").arg(fieldName));

			const auto [aId, aPin] = ctx.nextExecTarget(node.id, QStringLiteral("a"));
			const auto [bId, bPin] = ctx.nextExecTarget(node.id, QStringLiteral("b"));
			ctx.setScopedOutput(node.id, QStringLiteral("is_a"), localIsA);
			emitConditionalFork(ctx, localIsA, aId, aPin, bId, bPin, stopAtNodeId);
			outContinue = false;
			return true;
		});

	// Return
	registry.registerExecEmitter(
		QStringLiteral("core.flow.return"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			ctx.addLine(QStringLiteral("return;"));
			outContinue = false;
			return true;
		});

	// Get Variable (pure)
	registry.registerPureEmitter(
		QStringLiteral("core.var.get"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &) -> QString {
			const QString varRef = node.properties.value(QStringLiteral("variableId")).toString();
			const Core::VariableDecl *varDecl = ctx.document().findVariable(varRef);
			if (!varDecl)
			{
				ctx.addDiagnostic(
					DiagnosticSeverity::Error,
					node.id,
					QStringLiteral("Get Variable node references missing variable '%1'").arg(varRef));
				return QStringLiteral("default");
			}
			return varDecl->name;
		});

	// Set Variable (impure)
	registry.registerExecEmitter(
		QStringLiteral("core.var.set"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			const QString varRef = node.properties.value(QStringLiteral("variableId")).toString();
			const Core::VariableDecl *varDecl = ctx.document().findVariable(varRef);
			if (!varDecl)
			{
				ctx.addDiagnostic(
					DiagnosticSeverity::Error,
					node.id,
					QStringLiteral("Set Variable node references missing variable '%1'").arg(varRef));
				outContinue = false;
				return false;
			}
			const QString valueExpr = ctx.resolveInput(node.id, QStringLiteral("value"));
			ctx.addLine(QStringLiteral("%1 = %2;").arg(varDecl->name, valueExpr));
			ctx.setScopedOutput(node.id, QStringLiteral("value"), varDecl->name);
			outContinue = true;
			return true;
		});

	// Compare Float / Compare Int
	registry.registerPureEmitter(
		QStringLiteral("core.logic.compare_float"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &desc, const QString &) -> QString {
			const QString op = sanitizeCompareOperator(
				node.properties.value(QStringLiteral("op")).toString(desc.defaultProperties.value(QStringLiteral("op")).toString()),
				QStringLiteral(">"));
			const QString a = ctx.resolveInput(node.id, QStringLiteral("a"));
			const QString b = ctx.resolveInput(node.id, QStringLiteral("b"));
			return QStringLiteral("(%1 %2 %3)").arg(a, op, b);
		});

	registry.registerPureEmitter(
		QStringLiteral("core.logic.compare_int"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &desc, const QString &) -> QString {
			const QString op = sanitizeCompareOperator(
				node.properties.value(QStringLiteral("op")).toString(desc.defaultProperties.value(QStringLiteral("op")).toString()),
				QStringLiteral("=="));
			const QString a = ctx.resolveInput(node.id, QStringLiteral("a"));
			const QString b = ctx.resolveInput(node.id, QStringLiteral("b"));
			return QStringLiteral("(%1 %2 %3)").arg(a, op, b);
		});

	// Function Entry (exec passthrough; input pins are prebound per function scope)
	registry.registerExecEmitter(
		QStringLiteral("core.func.entry"),
		[](CSharpEmitContext &, const Core::NodeInstance &, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			outContinue = true;
			return true;
		});

	// Function Return
	registry.registerExecEmitter(
		QStringLiteral("core.func.return"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			const Core::FunctionGraph &g = ctx.graph();
			if (g.isEventGraph || g.outputs.empty())
			{
				ctx.addLine(QStringLiteral("return;"));
			}
			else if (g.outputs.size() == 1)
			{
				const QString valExpr = ctx.resolveInput(node.id, g.outputs[0].id);
				ctx.addLine(QStringLiteral("return %1;").arg(valExpr));
			}
			else
			{
				for (const Core::FunctionParam &p : g.outputs)
				{
					const QString valExpr = ctx.resolveInput(node.id, p.id);
					ctx.addLine(QStringLiteral("%1 = %2;").arg(p.name, valExpr));
				}
				ctx.addLine(QStringLiteral("return;"));
			}
			outContinue = false;
			return true;
		});

	// Call Function (Impure exec statement)
	registry.registerExecEmitter(
		QStringLiteral("core.func.call"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			const QString targetRef = node.properties.value(QStringLiteral("graphId")).toString();
			const Core::FunctionGraph *target = ctx.document().findGraph(targetRef);
			if (!target || target->isEventGraph)
			{
				ctx.addDiagnostic(
					DiagnosticSeverity::Error,
					node.id,
					QStringLiteral("Call Function references missing function '%1'").arg(targetRef));
				outContinue = false;
				return false;
			}

			QStringList args;
			for (const Core::FunctionParam &p : target->inputs)
				args << ctx.resolveInput(node.id, p.id);

			if (target->outputs.empty())
			{
				ctx.addLine(QStringLiteral("%1(%2);").arg(target->name, args.join(QStringLiteral(", "))));
			}
			else if (target->outputs.size() == 1)
			{
				const Core::FunctionParam &outP = target->outputs[0];
				const QString callExpr = QStringLiteral("%1(%2)").arg(target->name, args.join(QStringLiteral(", ")));
				if (ctx.graph().outgoingWires(node.id, outP.id).empty())
				{
					ctx.addLine(callExpr + QLatin1Char(';'));
				}
				else
				{
					const Core::TypeDescriptor *td = ctx.types().findType(outP.typeId);
					const QString csType = td ? td->csharpType : QStringLiteral("var");
					const QString varName = makeLocalPinVarName(node.id, outP.id);
					ctx.addLine(QStringLiteral("%1 %2 = %3;").arg(csType, varName, callExpr));
					ctx.setScopedOutput(node.id, outP.id, varName);
				}
			}
			else
			{
				for (const Core::FunctionParam &outP : target->outputs)
				{
					const Core::TypeDescriptor *td = ctx.types().findType(outP.typeId);
					const QString csType = td ? td->csharpType : QStringLiteral("object");
					const QString varName = makeLocalPinVarName(node.id, outP.id);
					args << QStringLiteral("out %1 %2").arg(csType, varName);
					ctx.setScopedOutput(node.id, outP.id, varName);
				}
				ctx.addLine(QStringLiteral("%1(%2);").arg(target->name, args.join(QStringLiteral(", "))));
			}

			outContinue = true;
			return true;
		});

	// Call Function (Pure expression)
	registry.registerPureEmitter(
		QStringLiteral("core.func.call"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &) -> QString {
			const QString targetRef = node.properties.value(QStringLiteral("graphId")).toString();
			const Core::FunctionGraph *target = ctx.document().findGraph(targetRef);
			if (!target || target->isEventGraph)
			{
				ctx.addDiagnostic(
					DiagnosticSeverity::Error,
					node.id,
					QStringLiteral("Pure Call Function references missing function '%1'").arg(targetRef));
				return QStringLiteral("default");
			}
			QStringList args;
			for (const Core::FunctionParam &p : target->inputs)
				args << ctx.resolveInput(node.id, p.id);
			return QStringLiteral("%1(%2)").arg(target->name, args.join(QStringLiteral(", ")));
		});

	// Reroute nodes (zero-cost passthrough)
	registry.registerExecEmitter(
		QStringLiteral("core.reroute.exec"),
		[](CSharpEmitContext &, const Core::NodeInstance &, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			outContinue = true;
			return true;
		});

	registry.registerPureEmitter(
		QStringLiteral("core.reroute.data"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &) -> QString {
			return ctx.resolveInput(node.id, QStringLiteral("in"));
		});
}

CSharpComponentBackend::CSharpComponentBackend(CSharpNodeEmitterRegistry emitters)
	: m_emitters(std::move(emitters))
{
}

CompileResult CSharpComponentBackend::compile(
	const Core::BlueprintDocument &doc,
	const Core::TypeRegistry &types,
	const Core::NodeCatalog &catalog) const
{
	CompileResult res;
	res.fileName = QStringLiteral("%1.cs").arg(doc.className);

	if (!isValidCSharpIdentifier(doc.className))
	{
		res.diagnostics.push_back(CompileDiagnostic{
			DiagnosticSeverity::Error,
			0,
			{},
			QStringLiteral("Invalid C# class name '%1'").arg(doc.className)
		});
	}

	QSet<QString> seenVarNames;
	for (const Core::VariableDecl &v : doc.variables)
	{
		if (!isValidCSharpIdentifier(v.name))
		{
			res.diagnostics.push_back(CompileDiagnostic{
				DiagnosticSeverity::Error,
				0,
				{},
				QStringLiteral("Invalid variable identifier '%1'").arg(v.name)
			});
		}
		if (seenVarNames.contains(v.name))
		{
			res.diagnostics.push_back(CompileDiagnostic{
				DiagnosticSeverity::Error,
				0,
				{},
				QStringLiteral("Duplicate variable name '%1'").arg(v.name)
			});
		}
		seenVarNames.insert(v.name);

		if (!types.findType(v.typeId))
		{
			res.diagnostics.push_back(CompileDiagnostic{
				DiagnosticSeverity::Error,
				0,
				{},
				QStringLiteral("Unknown variable type '%1' on variable '%2'").arg(v.typeId, v.name)
			});
		}
	}

	QStringList extraUsings;
	QSet<QString> seenUsings = {QStringLiteral("System"), QStringLiteral("Unigine")};
	QSet<QString> seenMethodNames;

	for (const Core::FunctionGraph &graph : doc.graphs)
	{
		if (!graph.isEventGraph)
		{
			if (!isValidCSharpIdentifier(graph.name))
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					0,
					{},
					QStringLiteral("Invalid function name '%1'").arg(graph.name),
					graph.id
				});
			}
			else if (seenMethodNames.contains(graph.name))
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					0,
					{},
					QStringLiteral("Duplicate function/method name '%1'").arg(graph.name),
					graph.id
				});
			}
			seenMethodNames.insert(graph.name);

			QSet<QString> seenParamNames;
			auto validateParams = [&](const std::vector<Core::FunctionParam> &params, const char *dirLabel) {
				for (const Core::FunctionParam &p : params)
				{
					if (!isValidCSharpIdentifier(p.name))
					{
						res.diagnostics.push_back(CompileDiagnostic{
							DiagnosticSeverity::Error,
							0,
							{},
							QStringLiteral("Function '%1' has invalid %2 parameter name '%3'")
								.arg(graph.name, QString::fromLatin1(dirLabel), p.name),
							graph.id
						});
					}
					if (seenParamNames.contains(p.name))
					{
						res.diagnostics.push_back(CompileDiagnostic{
							DiagnosticSeverity::Error,
							0,
							{},
							QStringLiteral("Function '%1' has duplicate parameter name '%2'")
								.arg(graph.name, p.name),
							graph.id
						});
					}
					seenParamNames.insert(p.name);
					if (!types.findType(p.typeId))
					{
						res.diagnostics.push_back(CompileDiagnostic{
							DiagnosticSeverity::Error,
							0,
							{},
							QStringLiteral("Function '%1' parameter '%2' uses unknown type '%3'")
								.arg(graph.name, p.name, p.typeId),
							graph.id
						});
					}
				}
			};
			validateParams(graph.inputs, "input");
			validateParams(graph.outputs, "output");

			if (graph.isPure && graph.outputs.size() != 1)
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					0,
					{},
					QStringLiteral("Pure function '%1' must have exactly 1 output parameter (currently has %2)")
						.arg(graph.name)
						.arg(graph.outputs.size()),
					graph.id
				});
			}
		}

		for (const Core::NodeInstance &node : graph.nodes)
		{
			const Core::NodeDescriptor *desc = catalog.findNode(node.descriptorId);
			if (!desc)
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					node.id,
					{},
					QStringLiteral("Unknown node descriptor '%1'").arg(node.descriptorId),
					graph.id
				});
				continue;
			}
			for (const QString &u : desc->binding.requiredUsings)
			{
				if (!u.isEmpty() && !seenUsings.contains(u))
				{
					seenUsings.insert(u);
					extraUsings << u;
				}
			}
			if (node.descriptorId == QStringLiteral("core.var.get") ||
				node.descriptorId == QStringLiteral("core.var.set"))
			{
				const QString varRef = node.properties.value(QStringLiteral("variableId")).toString();
				if (!doc.findVariable(varRef))
				{
					res.diagnostics.push_back(CompileDiagnostic{
						DiagnosticSeverity::Error,
						node.id,
						{},
						QStringLiteral("Variable node references missing variable '%1'").arg(varRef),
						graph.id
					});
				}
			}
			else if (node.descriptorId == QStringLiteral("core.func.call"))
			{
				const QString targetRef = node.properties.value(QStringLiteral("graphId")).toString();
				const Core::FunctionGraph *target = doc.findGraph(targetRef);
				if (!target || target->isEventGraph)
				{
					res.diagnostics.push_back(CompileDiagnostic{
						DiagnosticSeverity::Error,
						node.id,
						{},
						QStringLiteral("Call Function references missing function '%1'").arg(targetRef),
						graph.id
					});
				}
				else if (target->isPure && target->outputs.size() != 1)
				{
					res.diagnostics.push_back(CompileDiagnostic{
						DiagnosticSeverity::Error,
						node.id,
						{},
						QStringLiteral("Pure call to '%1' requires exactly 1 output parameter").arg(target->name),
						graph.id
					});
				}
			}
		}

		for (const Core::Wire &w : graph.wires)
		{
			const Core::NodeInstance *fromNode = graph.findNode(w.fromNodeId);
			const Core::NodeInstance *toNode = graph.findNode(w.toNodeId);
			if (!fromNode || !toNode)
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					fromNode ? w.toNodeId : w.fromNodeId,
					{},
					QStringLiteral("Wire #%1 references missing node").arg(w.id),
					graph.id
				});
				continue;
			}

			const auto fromPins = doc.resolveNodePins(*fromNode, catalog, &graph);
			const auto toPins = doc.resolveNodePins(*toNode, catalog, &graph);
			const Core::PinDescriptor *fromPin = findResolvedPin(fromPins, w.fromPinId, Core::PinDirection::Out);
			const Core::PinDescriptor *toPin = findResolvedPin(toPins, w.toPinId, Core::PinDirection::In);

			if (!fromPin || !toPin)
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					!fromPin ? w.fromNodeId : w.toNodeId,
					!fromPin ? w.fromPinId : w.toPinId,
					QStringLiteral("Wire #%1 references missing pin '%2' -> '%3'")
						.arg(w.id)
						.arg(w.fromPinId, w.toPinId),
					graph.id
				});
				continue;
			}

			if (!types.canConnect(fromPin->typeId, toPin->typeId))
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					w.toNodeId,
					w.toPinId,
					QStringLiteral("Incompatible pin types '%1' -> '%2'")
						.arg(fromPin->typeId, toPin->typeId),
					graph.id
				});
			}
		}
	}

	auto hasErrors = [&]() {
		return std::any_of(res.diagnostics.begin(), res.diagnostics.end(), [](const CompileDiagnostic &d) {
			return d.severity == DiagnosticSeverity::Error;
		});
	};

	if (hasErrors())
	{
		res.ok = false;
		return res;
	}

	// Emit methods per entry point and user-defined functions across graphs
	std::vector<std::pair<QString, QString>> extraFields;
	QSet<QString> emittedFieldKeys;
	std::vector<QStringList> methodBlocks;
	const int classMemberIndent = doc.namespaceName.isEmpty() ? 1 : 2;
	const QString methodBodyIndent(classMemberIndent + 1, QLatin1Char('\t'));

	for (const Core::FunctionGraph &graph : doc.graphs)
	{
		if (graph.isEventGraph)
		{
			std::vector<const Core::NodeInstance *> entries;
			for (const Core::NodeInstance &node : graph.nodes)
			{
				const Core::NodeDescriptor *desc = catalog.findNode(node.descriptorId);
				if (desc && desc->isEntryPoint)
					entries.push_back(&node);
			}
			std::sort(entries.begin(), entries.end(), [](const auto *a, const auto *b) {
				return a->id < b->id;
			});

			for (const Core::NodeInstance *entry : entries)
			{
				const Core::NodeDescriptor *desc = catalog.findNode(entry->descriptorId);
				QString methodName = entry->properties.value(QStringLiteral("methodName")).toString(
					desc->defaultProperties.value(QStringLiteral("methodName")).toString());
				if (!isValidCSharpIdentifier(methodName))
				{
					res.diagnostics.push_back(CompileDiagnostic{
						DiagnosticSeverity::Error,
						entry->id,
						{},
						QStringLiteral("Invalid entry method name '%1'").arg(methodName),
						graph.id
					});
					continue;
				}
				if (seenMethodNames.contains(methodName))
				{
					res.diagnostics.push_back(CompileDiagnostic{
						DiagnosticSeverity::Error,
						entry->id,
						{},
						QStringLiteral("Event method '%1' collides with function of the same name").arg(methodName),
						graph.id
					});
					continue;
				}
				const QString params = entry->properties.value(QStringLiteral("params")).toString(
					desc->defaultProperties.value(QStringLiteral("params")).toString());

				CompilerSession session(doc, graph, types, catalog, m_emitters, res.diagnostics, extraFields, emittedFieldKeys);
				session.setIndentLevel(classMemberIndent);
				session.openBlock(QStringLiteral("private void %1(%2)").arg(methodName, params));

				const auto pins = doc.resolveNodePins(*entry, catalog, &graph);
				const QString outExec = firstExecOutPinId(pins);
				session.emitFromExecPin(entry->id, outExec);

				session.closeBlock();
				methodBlocks.push_back(session.lines());
			}
			continue;
		}

		// User-defined function graph
		const QString access = sanitizeAccessModifier(graph.accessModifier);
		QString retType = QStringLiteral("void");
		if (graph.outputs.size() == 1)
		{
			const Core::TypeDescriptor *td = types.findType(graph.outputs[0].typeId);
			retType = td ? td->csharpType : QStringLiteral("object");
		}

		QStringList paramDecls;
		for (const Core::FunctionParam &p : graph.inputs)
		{
			const Core::TypeDescriptor *td = types.findType(p.typeId);
			const QString csType = td ? td->csharpType : QStringLiteral("object");
			paramDecls << QStringLiteral("%1 %2").arg(csType, p.name);
		}
		if (graph.outputs.size() >= 2)
		{
			for (const Core::FunctionParam &p : graph.outputs)
			{
				const Core::TypeDescriptor *td = types.findType(p.typeId);
				const QString csType = td ? td->csharpType : QStringLiteral("object");
				paramDecls << QStringLiteral("out %1 %2").arg(csType, p.name);
			}
		}

		CompilerSession session(doc, graph, types, catalog, m_emitters, res.diagnostics, extraFields, emittedFieldKeys);
		session.setIndentLevel(classMemberIndent);
		session.openBlock(QStringLiteral("%1 %2 %3(%4)").arg(access, retType, graph.name, paramDecls.join(QStringLiteral(", "))));

		const Core::NodeInstance *entryNode = nullptr;
		const Core::NodeInstance *returnNode = nullptr;
		for (const Core::NodeInstance &n : graph.nodes)
		{
			if (n.descriptorId == QStringLiteral("core.func.entry"))
			{
				if (!entryNode)
					entryNode = &n;
				for (const Core::FunctionParam &p : graph.inputs)
					session.setScopedOutput(n.id, p.id, p.name);
			}
			else if (n.descriptorId == QStringLiteral("core.func.return") && !returnNode)
			{
				returnNode = &n;
			}
		}

		if (graph.outputs.size() >= 2)
		{
			for (const Core::FunctionParam &p : graph.outputs)
				session.addLine(QStringLiteral("%1 = default;").arg(p.name));
		}

		if (graph.isPure)
		{
			if (!returnNode)
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					0,
					{},
					QStringLiteral("Pure function '%1' is missing a Return node").arg(graph.name),
					graph.id
				});
			}
			else if (graph.outputs.size() == 1)
			{
				const QString expr = session.resolveInput(returnNode->id, graph.outputs[0].id);
				session.addLine(QStringLiteral("return %1;").arg(expr));
			}
		}
		else
		{
			if (entryNode)
			{
				const auto pins = doc.resolveNodePins(*entryNode, catalog, &graph);
				const QString outExec = firstExecOutPinId(pins);
				session.emitFromExecPin(entryNode->id, outExec);
			}

			if (graph.outputs.size() == 1)
			{
				const QStringList &lines = session.lines();
				const bool endsWithTopReturn = !lines.isEmpty() &&
					(lines.back() == (methodBodyIndent + QStringLiteral("return;")) ||
					 lines.back().startsWith(methodBodyIndent + QStringLiteral("return ")));
				if (!endsWithTopReturn)
					session.addLine(QStringLiteral("return default;"));
			}
		}

		session.closeBlock();
		methodBlocks.push_back(session.lines());
	}

	if (hasErrors())
	{
		res.ok = false;
		return res;
	}

	// Assemble final C# file
	QStringList out;
	out << QStringLiteral("// Auto-generated by UnigineLogicGraph. Manual edits may be overwritten.");
	out << QStringLiteral("#region Math Variables");
	out << QStringLiteral("#if UNIGINE_DOUBLE");
	out << QStringLiteral("using Scalar = System.Double;");
	out << QStringLiteral("using Vec2 = Unigine.dvec2;");
	out << QStringLiteral("using Vec3 = Unigine.dvec3;");
	out << QStringLiteral("using Vec4 = Unigine.dvec4;");
	out << QStringLiteral("using Mat4 = Unigine.dmat4;");
	out << QStringLiteral("#else");
	out << QStringLiteral("using Scalar = System.Single;");
	out << QStringLiteral("using Vec2 = Unigine.vec2;");
	out << QStringLiteral("using Vec3 = Unigine.vec3;");
	out << QStringLiteral("using Vec4 = Unigine.vec4;");
	out << QStringLiteral("using Mat4 = Unigine.mat4;");
	out << QStringLiteral("#endif");
	out << QStringLiteral("#endregion");
	out << QString();
	out << QStringLiteral("using System;");
	out << QStringLiteral("using Unigine;");
	for (const QString &u : extraUsings)
		out << QStringLiteral("using %1;").arg(u);
	out << QString();

	const QString classIndent(classMemberIndent - 1, QLatin1Char('\t'));
	const QString memberIndent(classMemberIndent, QLatin1Char('\t'));

	if (!doc.namespaceName.isEmpty())
	{
		out << QStringLiteral("namespace %1").arg(doc.namespaceName);
		out << QStringLiteral("{");
	}

	const QString baseCls = doc.baseClass.isEmpty() ? QStringLiteral("Component") : doc.baseClass;
	out << QStringLiteral("%1public partial class %2 : %3").arg(classIndent, doc.className, baseCls);
	out << QStringLiteral("%1{").arg(classIndent);

	bool hasClassMembers = false;
	for (const Core::VariableDecl &v : doc.variables)
	{
		const Core::TypeDescriptor *td = types.findType(v.typeId);
		const QString csType = td ? td->csharpType : QStringLiteral("object");
		const QString literal = types.formatLiteralCSharp(v.typeId, v.defaultValue);

		if (v.showInEditor)
			out << QStringLiteral("%1[ShowInEditor]").arg(memberIndent);
		if (!v.category.isEmpty() || !v.tooltip.isEmpty())
		{
			QStringList paramArgs;
			if (!v.category.isEmpty())
				paramArgs << QStringLiteral("Group = %1").arg(escapeCSharpAttributeString(v.category));
			if (!v.tooltip.isEmpty())
				paramArgs << QStringLiteral("Tooltip = %1").arg(escapeCSharpAttributeString(v.tooltip));
			out << QStringLiteral("%1[Parameter(%2)]").arg(memberIndent, paramArgs.join(QStringLiteral(", ")));
		}
		out << QStringLiteral("%1public %2 %3 = %4;").arg(memberIndent, csType, v.name, literal);
		hasClassMembers = true;
	}

	if (!extraFields.empty())
	{
		if (hasClassMembers)
			out << QString();
		for (const auto &[key, decl] : extraFields)
		{
			Q_UNUSED(key);
			out << (memberIndent + decl);
		}
		hasClassMembers = true;
	}

	for (const QStringList &mb : methodBlocks)
	{
		if (hasClassMembers)
			out << QString();
		for (const QString &line : mb)
			out << line;
		hasClassMembers = true;
	}

	if (methodBlocks.empty())
	{
		if (hasClassMembers)
			out << QString();
		out << QStringLiteral("%1private void Init()").arg(memberIndent);
		out << QStringLiteral("%1{").arg(memberIndent);
		out << QStringLiteral("%1}").arg(memberIndent);
	}

	out << QStringLiteral("%1}").arg(classIndent);
	if (!doc.namespaceName.isEmpty())
		out << QStringLiteral("}");

	res.ok = true;
	res.generatedCode = out.join(QLatin1Char('\n')) + QLatin1Char('\n');
	return res;
}

} // namespace LogicGraph::Codegen
