#include "CSharpComponentBackend.h"

#include <QJsonArray>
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

bool isLatentExecOutput(
	const Core::NodeInstance &node,
	const Core::NodeDescriptor *desc,
	const QString &pinId)
{
	if (node.descriptorId == QStringLiteral("core.time.delay") ||
		node.descriptorId == QStringLiteral("core.time.retriggerable_delay"))
	{
		return pinId == QStringLiteral("completed");
	}
	if (node.descriptorId == QStringLiteral("core.time.set_timer"))
		return pinId == QStringLiteral("on_tick");
	if (node.descriptorId == QStringLiteral("core.event.bind_dispatcher") ||
		(desc && desc->binding.kind == QStringLiteral("event_bind")))
	{
		return pinId == QStringLiteral("on_event");
	}
	return false;
}

bool emitEventBindNode(
	CSharpEmitContext &ctx,
	const Core::NodeInstance &node,
	const Core::NodeDescriptor &desc,
	const QString &enteredPinId,
	bool isDispatcher);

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
		QSet<QString> &emittedFieldKeys,
		QStringList &extraUsings,
		QSet<QString> &seenUsings,
		std::vector<QStringList> &helperMethods,
		QSet<QString> &emittedHelperKeys,
		std::vector<QStringList> &timerTickBlocks,
		QSet<QString> &emittedTimerTickKeys,
		std::vector<QStringList> &shutdownBlocks,
		QSet<QString> &emittedShutdownKeys,
		const CompileOptions &options = CompileOptions{})
		: m_doc(doc)
		, m_graph(graph)
		, m_types(types)
		, m_catalog(catalog)
		, m_emitters(emitters)
		, m_diagnostics(diagnostics)
		, m_extraFields(extraFields)
		, m_emittedFieldKeys(emittedFieldKeys)
		, m_extraUsings(extraUsings)
		, m_seenUsings(seenUsings)
		, m_helperMethods(helperMethods)
		, m_emittedHelperKeys(emittedHelperKeys)
		, m_timerTickBlocks(timerTickBlocks)
		, m_emittedTimerTickKeys(emittedTimerTickKeys)
		, m_shutdownBlocks(shutdownBlocks)
		, m_emittedShutdownKeys(emittedShutdownKeys)
		, m_options(options)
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

	void closeBlock(const QString &suffix = {}) override
	{
		popScope();
		if (m_indentLevel > 0)
			--m_indentLevel;
		addLine(QStringLiteral("}") + suffix);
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

	quint64 findMultiMergeNode(const std::vector<quint64> &branchStarts) const override
	{
		if (branchStarts.size() < 2)
			return 0;
		for (quint64 s : branchStarts)
		{
			if (s == 0)
				return 0;
		}

		std::vector<std::unordered_map<quint64, int>> dists;
		dists.reserve(branchStarts.size());
		for (quint64 s : branchStarts)
			dists.push_back(collectReachableExecDistances(s));

		quint64 bestNode = 0;
		int bestTotalDist = std::numeric_limits<int>::max();
		int bestDist0 = std::numeric_limits<int>::max();

		for (const auto &[id, d0] : dists.front())
		{
			bool allReach = true;
			int total = d0;
			for (size_t k = 1; k < dists.size(); ++k)
			{
				const auto it = dists[k].find(id);
				if (it == dists[k].end())
				{
					allReach = false;
					break;
				}
				total += it->second;
			}
			if (allReach && (total < bestTotalDist || (total == bestTotalDist && d0 < bestDist0)))
			{
				bestTotalDist = total;
				bestDist0 = d0;
				bestNode = id;
			}
		}
		return bestNode;
	}

	bool lastLineIsTerminator() const override
	{
		for (int i = m_lines.size() - 1; i >= 0; --i)
		{
			const QString trimmed = m_lines[i].trimmed();
			if (trimmed.isEmpty())
				continue;
			return trimmed == QStringLiteral("return;") ||
				trimmed.startsWith(QStringLiteral("return ")) ||
				trimmed == QStringLiteral("break;") ||
				trimmed == QStringLiteral("continue;");
		}
		return false;
	}

	void emitFromExecPin(quint64 nodeId, const QString &outExecPinId, quint64 stopAtNodeId = 0) override
	{
		const auto [nextId, nextPin] = nextExecTarget(nodeId, outExecPinId);
		if (nextId != 0)
			emitSubChain(nextId, nextPin, stopAtNodeId, nodeId, outExecPinId);
	}

	void emitSubChain(
		quint64 startNodeId,
		const QString &startInPinId,
		quint64 stopAtNodeId = 0,
		quint64 fromNodeId = 0,
		const QString &fromOutPinId = {}) override
	{
		quint64 curId = startNodeId;
		QString curInPin = startInPinId;
		quint64 prevNodeId = fromNodeId;
		QString prevOutPin = fromOutPinId;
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

			if (m_options.enableDebugInstrumentation)
			{
				addLine(QStringLiteral("_LgTrace(%1, %2UL, %3, %4UL, %5);")
					.arg(escapeCSharpAttributeString(m_graph.id))
					.arg(prevNodeId)
					.arg(escapeCSharpAttributeString(prevOutPin))
					.arg(curId)
					.arg(escapeCSharpAttributeString(curInPin)));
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
				if (m_options.enableDebugInstrumentation && nextId != 0 && nextId == stopAtNodeId)
				{
					addLine(QStringLiteral("_LgTraceWire(%1, %2UL, %3, %4UL, %5);")
						.arg(escapeCSharpAttributeString(m_graph.id))
						.arg(curId)
						.arg(escapeCSharpAttributeString(nextOutPin))
						.arg(nextId)
						.arg(escapeCSharpAttributeString(nextPin)));
				}
				prevNodeId = curId;
				prevOutPin = nextOutPin;
				curId = nextId;
				curInPin = nextPin;
			}
			else if (desc->binding.kind == QStringLiteral("event_bind"))
			{
				if (!emitEventBindNode(*this, *node, *desc, curInPin, false))
					break;
				if (curInPin == QStringLiteral("unbind"))
					break;
				const auto pins = m_doc.resolveNodePins(*node, m_catalog, &m_graph);
				const QString nextOutPin = firstExecOutPinId(pins);
				const auto [nextId, nextPin] = nextExecTarget(curId, nextOutPin);
				if (m_options.enableDebugInstrumentation && nextId != 0 && nextId == stopAtNodeId)
				{
					addLine(QStringLiteral("_LgTraceWire(%1, %2UL, %3, %4UL, %5);")
						.arg(escapeCSharpAttributeString(m_graph.id))
						.arg(curId)
						.arg(escapeCSharpAttributeString(nextOutPin))
						.arg(nextId)
						.arg(escapeCSharpAttributeString(nextPin)));
				}
				prevNodeId = curId;
				prevOutPin = nextOutPin;
				curId = nextId;
				curInPin = nextPin;
			}
			else if (desc->binding.kind == QStringLiteral("stmt"))
			{
				emitStatementNode(*node, *desc);
				const auto pins = m_doc.resolveNodePins(*node, m_catalog, &m_graph);
				const QString nextOutPin = firstExecOutPinId(pins);
				const auto [nextId, nextPin] = nextExecTarget(curId, nextOutPin);
				if (m_options.enableDebugInstrumentation && nextId != 0 && nextId == stopAtNodeId)
				{
					addLine(QStringLiteral("_LgTraceWire(%1, %2UL, %3, %4UL, %5);")
						.arg(escapeCSharpAttributeString(m_graph.id))
						.arg(curId)
						.arg(escapeCSharpAttributeString(nextOutPin))
						.arg(nextId)
						.arg(escapeCSharpAttributeString(nextPin)));
				}
				prevNodeId = curId;
				prevOutPin = nextOutPin;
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

	void requireUsing(const QString &usingNamespace) override
	{
		if (usingNamespace.isEmpty() || m_seenUsings.contains(usingNamespace))
			return;
		m_seenUsings.insert(usingNamespace);
		m_extraUsings << usingNamespace;
	}

	void requireHelperMethod(const QString &helperKey, const QStringList &methodLines) override
	{
		if (m_emittedHelperKeys.contains(helperKey))
			return;
		m_emittedHelperKeys.insert(helperKey);
		m_helperMethods.push_back(methodLines);
	}

	void requireTimerTickBlock(const QString &tickKey, const QStringList &blockLines) override
	{
		if (m_emittedTimerTickKeys.contains(tickKey))
			return;
		m_emittedTimerTickKeys.insert(tickKey);
		m_timerTickBlocks.push_back(blockLines);
	}

	void requireShutdownBlock(const QString &shutdownKey, const QStringList &blockLines) override
	{
		if (m_emittedShutdownKeys.contains(shutdownKey))
			return;
		m_emittedShutdownKeys.insert(shutdownKey);
		m_shutdownBlocks.push_back(blockLines);
	}

	void enterCallbackScope() override { ++m_callbackDepth; }
	void leaveCallbackScope() override
	{
		if (m_callbackDepth > 0)
			--m_callbackDepth;
	}
	bool inCallbackScope() const override { return m_callbackDepth > 0; }

	void enterLoopScope(quint64 loopNodeId) override
	{
		m_loopStack.push_back({loopNodeId, m_callbackDepth});
	}

	void leaveLoopScope(quint64 loopNodeId) override
	{
		if (!m_loopStack.empty() && m_loopStack.back().loopNodeId == loopNodeId)
			m_loopStack.pop_back();
	}

	bool isInsideLoop(quint64 loopNodeId) const override
	{
		for (const LoopScopeEntry &e : m_loopStack)
		{
			if (e.loopNodeId == loopNodeId && e.callbackDepth == m_callbackDepth)
				return true;
		}
		return false;
	}

	bool isInnermostLoop(quint64 loopNodeId) const override
	{
		return !m_loopStack.empty() &&
			m_loopStack.back().loopNodeId == loopNodeId &&
			m_loopStack.back().callbackDepth == m_callbackDepth;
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
			const Core::NodeDescriptor *desc = m_catalog.findNode(node->descriptorId);
			const auto pins = m_doc.resolveNodePins(*node, m_catalog, &m_graph);
			for (const Core::PinDescriptor &p : pins)
			{
				if (p.direction != Core::PinDirection::Out || p.kind != Core::PinKind::Exec)
					continue;
				if (isLatentExecOutput(*node, desc, p.id))
					continue;
				for (const Core::Wire *w : m_graph.outgoingWires(u, p.id))
				{
					if (w->toPinId == QStringLiteral("break") ||
						w->toPinId == QStringLiteral("cancel") ||
						w->toPinId == QStringLiteral("reset") ||
						w->toPinId == QStringLiteral("unbind"))
					{
						continue;
					}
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
	QStringList &m_extraUsings;
	QSet<QString> &m_seenUsings;
	std::vector<QStringList> &m_helperMethods;
	QSet<QString> &m_emittedHelperKeys;
	std::vector<QStringList> &m_timerTickBlocks;
	QSet<QString> &m_emittedTimerTickKeys;
	std::vector<QStringList> &m_shutdownBlocks;
	QSet<QString> &m_emittedShutdownKeys;
	CompileOptions m_options;
	std::vector<ScopeFrame> m_scopes;
	std::unordered_set<quint64> m_activePureEval;
	QStringList m_lines;
	struct LoopScopeEntry
	{
		quint64 loopNodeId = 0;
		int callbackDepth = 0;
	};
	std::vector<LoopScopeEntry> m_loopStack;
	int m_indentLevel = 0;
	int m_callbackDepth = 0;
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
	quint64 stopAtNodeId,
	quint64 sourceNodeId = 0,
	const QString &trueOutPin = {},
	const QString &falseOutPin = {})
{
	const quint64 mergeId = ctx.findMergeNode(trueId, falseId);
	const quint64 branchStopId = (mergeId != 0) ? mergeId : stopAtNodeId;
	const bool hasTrue = (trueId != 0 && trueId != branchStopId);
	const bool hasFalse = (falseId != 0 && falseId != branchStopId);

	if (hasTrue)
	{
		ctx.openBlock(QStringLiteral("if (%1)").arg(condExpr));
		ctx.emitSubChain(trueId, truePin, branchStopId, sourceNodeId, trueOutPin);
		ctx.closeBlock();

		if (hasFalse)
		{
			ctx.openBlock(QStringLiteral("else"));
			ctx.emitSubChain(falseId, falsePin, branchStopId, sourceNodeId, falseOutPin);
			ctx.closeBlock();
		}
	}
	else if (hasFalse)
	{
		ctx.openBlock(QStringLiteral("if (!(%1))").arg(condExpr));
		ctx.emitSubChain(falseId, falsePin, branchStopId, sourceNodeId, falseOutPin);
		ctx.closeBlock();
	}

	if (mergeId != 0 && mergeId != stopAtNodeId)
		ctx.emitSubChain(mergeId, QStringLiteral("exec"), stopAtNodeId);
}

struct SwitchCaseSpec
{
	QString pinId;
	QString csharpLiteral;
};

void emitSwitchBlock(
	CSharpEmitContext &ctx,
	const Core::NodeInstance &node,
	const QString &selectorExpr,
	const std::vector<SwitchCaseSpec> &cases,
	quint64 defId,
	const QString &defPin,
	quint64 stopAtNodeId)
{
	std::vector<quint64> branchStarts;
	branchStarts.reserve(cases.size() + 1);
	bool allWired = (defId != 0);
	for (const SwitchCaseSpec &c : cases)
	{
		const auto [tid, tpin] = ctx.nextExecTarget(node.id, c.pinId);
		Q_UNUSED(tpin);
		if (tid == 0)
			allWired = false;
		else
			branchStarts.push_back(tid);
	}
	if (defId != 0)
		branchStarts.push_back(defId);

	const quint64 mergeId = allWired ? ctx.findMultiMergeNode(branchStarts) : 0;
	const quint64 branchStopId = (mergeId != 0) ? mergeId : stopAtNodeId;

	ctx.openBlock(QStringLiteral("switch (%1)").arg(selectorExpr));
	for (const SwitchCaseSpec &c : cases)
	{
		const auto [tid, tpin] = ctx.nextExecTarget(node.id, c.pinId);
		ctx.openBlock(QStringLiteral("case %1:").arg(c.csharpLiteral));
		if (tid != 0 && tid != branchStopId)
			ctx.emitSubChain(tid, tpin, branchStopId, node.id, c.pinId);
		if (!ctx.lastLineIsTerminator())
			ctx.addLine(QStringLiteral("break;"));
		ctx.closeBlock();
	}

	if (defId != 0 && defId != branchStopId)
	{
		ctx.openBlock(QStringLiteral("default:"));
		ctx.emitSubChain(defId, defPin, branchStopId, node.id, QStringLiteral("default"));
		if (!ctx.lastLineIsTerminator())
			ctx.addLine(QStringLiteral("break;"));
		ctx.closeBlock();
	}
	else if (defId == 0)
	{
		ctx.openBlock(QStringLiteral("default:"));
		ctx.addLine(QStringLiteral("break;"));
		ctx.closeBlock();
	}
	ctx.closeBlock();

	if (mergeId != 0 && mergeId != stopAtNodeId)
		ctx.emitSubChain(mergeId, QStringLiteral("exec"), stopAtNodeId);
}

void emitDelayNode(
	CSharpEmitContext &ctx,
	const Core::NodeInstance &node,
	const QString &enteredPinId,
	bool retriggerable)
{
	const QString activeField = QStringLiteral("_delay_%1_active").arg(node.id);
	const QString remField = QStringLiteral("_delay_%1_remaining").arg(node.id);
	const QString cbField = QStringLiteral("_delay_%1_onComplete").arg(node.id);

	ctx.requireField(activeField, QStringLiteral("private bool %1 = false;").arg(activeField));
	ctx.requireField(remField, QStringLiteral("private float %1 = 0.0f;").arg(remField));
	ctx.requireField(cbField, QStringLiteral("private Action %1 = null;").arg(cbField));

	ctx.requireTimerTickBlock(QStringLiteral("delay_%1").arg(node.id), {
		QStringLiteral("if (%1)").arg(activeField),
		QStringLiteral("{"),
		QStringLiteral("\t%1 -= _dt;").arg(remField),
		QStringLiteral("\tif (%1 <= 0.0f)").arg(remField),
		QStringLiteral("\t{"),
		QStringLiteral("\t\t%1 = false;").arg(activeField),
		QStringLiteral("\t\tAction _cb = %1;").arg(cbField),
		QStringLiteral("\t\t%1 = null;").arg(cbField),
		QStringLiteral("\t\t_cb?.Invoke();"),
		QStringLiteral("\t}"),
		QStringLiteral("}")
	});

	ctx.requireShutdownBlock(QStringLiteral("delay_%1").arg(node.id), {
		QStringLiteral("%1 = false;").arg(activeField),
		QStringLiteral("%1 = null;").arg(cbField)
	});

	if (enteredPinId == QStringLiteral("cancel"))
	{
		ctx.addLine(QStringLiteral("%1 = false;").arg(activeField));
		ctx.addLine(QStringLiteral("%1 = null;").arg(cbField));
		return;
	}

	const QString durExpr = ctx.resolveInput(node.id, QStringLiteral("duration"));
	if (!retriggerable)
		ctx.openBlock(QStringLiteral("if (!%1)").arg(activeField));

	ctx.addLine(QStringLiteral("%1 = MathLib.Max(0.0f, %2);").arg(remField, durExpr));
	ctx.openBlock(QStringLiteral("%1 = () =>").arg(cbField));
	ctx.enterCallbackScope();
	ctx.emitFromExecPin(node.id, QStringLiteral("completed"), 0);
	ctx.leaveCallbackScope();
	ctx.closeBlock(QStringLiteral(";"));
	ctx.addLine(QStringLiteral("%1 = true;").arg(activeField));

	if (!retriggerable)
		ctx.closeBlock();
}

void ensureNamedTimerRuntime(CSharpEmitContext &ctx)
{
	ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
	ctx.requireField(
		QStringLiteral("_lgTimers"),
		QStringLiteral("private readonly List<_LgTimerEntry> _lgTimers = new List<_LgTimerEntry>();"));

	ctx.requireHelperMethod(QStringLiteral("_lgTimerRuntime"), {
		QStringLiteral("private sealed class _LgTimerEntry"),
		QStringLiteral("{"),
		QStringLiteral("\tpublic string Name;"),
		QStringLiteral("\tpublic float Interval;"),
		QStringLiteral("\tpublic float Elapsed;"),
		QStringLiteral("\tpublic bool Looping;"),
		QStringLiteral("\tpublic Action Callback;"),
		QStringLiteral("}"),
		QString(),
		QStringLiteral("private void _SetLgTimer(string name, float interval, bool looping, Action callback)"),
		QStringLiteral("{"),
		QStringLiteral("\tif (string.IsNullOrEmpty(name))"),
		QStringLiteral("\t\treturn;"),
		QStringLiteral("\tfloat safeInterval = MathLib.Max(0.0f, interval);"),
		QStringLiteral("\tfor (int i = 0; i < _lgTimers.Count; i++)"),
		QStringLiteral("\t{"),
		QStringLiteral("\t\tif (_lgTimers[i].Name == name)"),
		QStringLiteral("\t\t{"),
		QStringLiteral("\t\t\t_lgTimers[i].Interval = safeInterval;"),
		QStringLiteral("\t\t\t_lgTimers[i].Elapsed = 0.0f;"),
		QStringLiteral("\t\t\t_lgTimers[i].Looping = looping;"),
		QStringLiteral("\t\t\t_lgTimers[i].Callback = callback;"),
		QStringLiteral("\t\t\treturn;"),
		QStringLiteral("\t\t}"),
		QStringLiteral("\t}"),
		QStringLiteral("\t_lgTimers.Add(new _LgTimerEntry { Name = name, Interval = safeInterval, Elapsed = 0.0f, Looping = looping, Callback = callback });"),
		QStringLiteral("}"),
		QString(),
		QStringLiteral("private void _ClearLgTimer(string name)"),
		QStringLiteral("{"),
		QStringLiteral("\tif (string.IsNullOrEmpty(name))"),
		QStringLiteral("\t\treturn;"),
		QStringLiteral("\tfor (int i = _lgTimers.Count - 1; i >= 0; i--)"),
		QStringLiteral("\t{"),
		QStringLiteral("\t\tif (_lgTimers[i].Name == name)"),
		QStringLiteral("\t\t\t_lgTimers.RemoveAt(i);"),
		QStringLiteral("\t}"),
		QStringLiteral("}"),
		QString(),
		QStringLiteral("private bool _IsLgTimerActive(string name)"),
		QStringLiteral("{"),
		QStringLiteral("\tif (string.IsNullOrEmpty(name))"),
		QStringLiteral("\t\treturn false;"),
		QStringLiteral("\tfor (int i = 0; i < _lgTimers.Count; i++)"),
		QStringLiteral("\t{"),
		QStringLiteral("\t\tif (_lgTimers[i].Name == name)"),
		QStringLiteral("\t\t\treturn true;"),
		QStringLiteral("\t}"),
		QStringLiteral("\treturn false;"),
		QStringLiteral("}")
	});

	ctx.requireTimerTickBlock(QStringLiteral("_lgNamedTimers"), {
		QStringLiteral("if (_lgTimers.Count > 0)"),
		QStringLiteral("{"),
		QStringLiteral("\tList<Action> _due = null;"),
		QStringLiteral("\tfor (int i = _lgTimers.Count - 1; i >= 0; i--)"),
		QStringLiteral("\t{"),
		QStringLiteral("\t\t_LgTimerEntry t = _lgTimers[i];"),
		QStringLiteral("\t\tt.Elapsed += _dt;"),
		QStringLiteral("\t\tif (t.Elapsed >= t.Interval)"),
		QStringLiteral("\t\t{"),
		QStringLiteral("\t\t\tif (t.Callback != null)"),
		QStringLiteral("\t\t\t{"),
		QStringLiteral("\t\t\t\tif (_due == null)"),
		QStringLiteral("\t\t\t\t\t_due = new List<Action>();"),
		QStringLiteral("\t\t\t\t_due.Add(t.Callback);"),
		QStringLiteral("\t\t\t}"),
		QStringLiteral("\t\t\tif (t.Looping)"),
		QStringLiteral("\t\t\t\tt.Elapsed = t.Interval > 0.0f ? (t.Elapsed % t.Interval) : 0.0f;"),
		QStringLiteral("\t\t\telse"),
		QStringLiteral("\t\t\t\t_lgTimers.RemoveAt(i);"),
		QStringLiteral("\t\t}"),
		QStringLiteral("\t}"),
		QStringLiteral("\tif (_due != null)"),
		QStringLiteral("\t{"),
		QStringLiteral("\t\tfor (int i = _due.Count - 1; i >= 0; i--)"),
		QStringLiteral("\t\t\t_due[i]?.Invoke();"),
		QStringLiteral("\t}"),
		QStringLiteral("}")
	});

	ctx.requireShutdownBlock(QStringLiteral("_lgNamedTimers"), {
		QStringLiteral("_lgTimers.Clear();")
	});
}

void ensureIsValidHelper(CSharpEmitContext &ctx)
{
	ctx.requireHelperMethod(QStringLiteral("_isValidObject"), {
		QStringLiteral("private static bool _IsValidObject(object obj)"),
		QStringLiteral("{"),
		QStringLiteral("\tif (obj == null)"),
		QStringLiteral("\t\treturn false;"),
		QStringLiteral("\tif (obj is Node n)"),
		QStringLiteral("\t\treturn !n.IsDeleted;"),
		QStringLiteral("\tif (obj is Component c)"),
		QStringLiteral("\t\treturn c.node != null && !c.node.IsDeleted;"),
		QStringLiteral("\treturn true;"),
		QStringLiteral("}")
	});
}

void ensureArrayGetHelper(CSharpEmitContext &ctx)
{
	ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
	ctx.requireHelperMethod(QStringLiteral("_lgArrayGet"), {
		QStringLiteral("private static T _LgArrayGet<T>(List<T> list, int index)"),
		QStringLiteral("{"),
		QStringLiteral("\treturn (list != null && index >= 0 && index < list.Count) ? list[index] : default;"),
		QStringLiteral("}")
	});
}

void ensureArraySetHelper(CSharpEmitContext &ctx)
{
	ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
	ctx.requireHelperMethod(QStringLiteral("_lgArraySet"), {
		QStringLiteral("private static void _LgArraySet<T>(List<T> list, int index, T item)"),
		QStringLiteral("{"),
		QStringLiteral("\tif (list != null && index >= 0 && index < list.Count)"),
		QStringLiteral("\t\tlist[index] = item;"),
		QStringLiteral("}")
	});
}

void ensureArrayAddHelper(CSharpEmitContext &ctx)
{
	ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
	ctx.requireHelperMethod(QStringLiteral("_lgArrayAdd"), {
		QStringLiteral("private static int _LgArrayAdd<T>(List<T> list, T item)"),
		QStringLiteral("{"),
		QStringLiteral("\tif (list == null)"),
		QStringLiteral("\t\treturn -1;"),
		QStringLiteral("\tlist.Add(item);"),
		QStringLiteral("\treturn list.Count - 1;"),
		QStringLiteral("}")
	});
}

void ensureArrayRemoveAtHelper(CSharpEmitContext &ctx)
{
	ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
	ctx.requireHelperMethod(QStringLiteral("_lgArrayRemoveAt"), {
		QStringLiteral("private static void _LgArrayRemoveAt<T>(List<T> list, int index)"),
		QStringLiteral("{"),
		QStringLiteral("\tif (list != null && index >= 0 && index < list.Count)"),
		QStringLiteral("\t\tlist.RemoveAt(index);"),
		QStringLiteral("}")
	});
}

bool emitEventBindNode(
	CSharpEmitContext &ctx,
	const Core::NodeInstance &node,
	const Core::NodeDescriptor &desc,
	const QString &enteredPinId,
	bool isDispatcher)
{
	QString eventMember;
	if (isDispatcher)
	{
		const QString dispRef = node.properties.value(QStringLiteral("dispatcherId")).toString();
		const Core::EventDispatcherDecl *disp = ctx.document().findEventDispatcher(dispRef);
		if (!disp)
		{
			ctx.addDiagnostic(
				DiagnosticSeverity::Error,
				node.id,
				QStringLiteral("Bind Event Dispatcher references missing dispatcher '%1'").arg(dispRef));
			return false;
		}
		eventMember = disp->name;
	}
	else
	{
		eventMember = desc.binding.templateText.trimmed();
		if (eventMember.isEmpty())
		{
			ctx.addDiagnostic(
				DiagnosticSeverity::Error,
				node.id,
				QStringLiteral("External event bind node '%1' is missing event name in templateText").arg(desc.id));
			return false;
		}
	}

	const auto pins = ctx.document().resolveNodePins(node, ctx.catalog(), &ctx.graph());
	const Core::PinDescriptor *targetPin = findResolvedPin(pins, QStringLiteral("target"), Core::PinDirection::In);
	const bool hasTarget = (targetPin != nullptr);
	QString targetCsType = QStringLiteral("Component");
	if (targetPin)
		targetCsType = ctx.types().csharpTypeFor(targetPin->typeId);

	struct EvParam
	{
		QString pinId;
		QString csType;
		QString localVar;
	};
	std::vector<EvParam> evParams;
	int pIdx = 0;
	for (const Core::PinDescriptor &p : pins)
	{
		if (p.direction == Core::PinDirection::Out && p.kind == Core::PinKind::Data)
		{
			if (Core::isArrayTypeId(p.typeId))
				ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
			evParams.push_back({
				p.id,
				ctx.types().csharpTypeFor(p.typeId),
				QStringLiteral("_ev_%1_%2").arg(node.id).arg(pIdx++)
			});
		}
	}

	QStringList typeArgs;
	QStringList lambdaParams;
	for (const EvParam &ep : evParams)
	{
		typeArgs << ep.csType;
		lambdaParams << QStringLiteral("%1 %2").arg(ep.csType, ep.localVar);
	}
	const QString delegateType = typeArgs.isEmpty()
		? QStringLiteral("Action")
		: QStringLiteral("Action<%1>").arg(typeArgs.join(QStringLiteral(", ")));
	const QString handlerField = QStringLiteral("_evHandler_%1").arg(node.id);
	const QString targetField = QStringLiteral("_evTarget_%1").arg(node.id);
	ctx.requireField(handlerField, QStringLiteral("private %1 %2 = null;").arg(delegateType, handlerField));

	if (hasTarget)
	{
		ctx.requireField(targetField, QStringLiteral("private %1 %2 = null;").arg(targetCsType, targetField));
		ctx.requireShutdownBlock(QStringLiteral("ev_%1").arg(node.id), {
			QStringLiteral("if (%1 != null && %2 != null)").arg(handlerField, targetField),
			QStringLiteral("{"),
			QStringLiteral("\t%1.%2 -= %3;").arg(targetField, eventMember, handlerField),
			QStringLiteral("\t%1 = null;").arg(targetField),
			QStringLiteral("\t%1 = null;").arg(handlerField),
			QStringLiteral("}")
		});

		if (enteredPinId == QStringLiteral("unbind"))
		{
			ctx.openBlock(QStringLiteral("if (%1 != null && %2 != null)").arg(handlerField, targetField));
			ctx.addLine(QStringLiteral("%1.%2 -= %3;").arg(targetField, eventMember, handlerField));
			ctx.addLine(QStringLiteral("%1 = null;").arg(targetField));
			ctx.addLine(QStringLiteral("%1 = null;").arg(handlerField));
			ctx.closeBlock();
		}
		else
		{
			const QString targetExpr = ctx.resolveInput(node.id, QStringLiteral("target"));
			const QString curVar = QStringLiteral("_evCur_%1").arg(node.id);
			ctx.addLine(QStringLiteral("var %1 = %2;").arg(curVar, targetExpr));
			ctx.openBlock(QStringLiteral("if (%1 != null && %2 != null)").arg(handlerField, targetField));
			ctx.addLine(QStringLiteral("%1.%2 -= %3;").arg(targetField, eventMember, handlerField));
			ctx.addLine(QStringLiteral("%1 = null;").arg(targetField));
			ctx.addLine(QStringLiteral("%1 = null;").arg(handlerField));
			ctx.closeBlock();

			ctx.openBlock(QStringLiteral("if (%1 != null)").arg(curVar));
			ctx.addLine(QStringLiteral("%1 = %2;").arg(targetField, curVar));
			ctx.openBlock(QStringLiteral("%1 = (%2) =>").arg(handlerField, lambdaParams.join(QStringLiteral(", "))));
			for (const EvParam &ep : evParams)
				ctx.setScopedOutput(node.id, ep.pinId, ep.localVar);
			ctx.enterCallbackScope();
			ctx.emitFromExecPin(node.id, QStringLiteral("on_event"), 0);
			ctx.leaveCallbackScope();
			ctx.closeBlock(QStringLiteral(";"));
			ctx.addLine(QStringLiteral("%1.%2 += %3;").arg(targetField, eventMember, handlerField));
			ctx.closeBlock();
		}
	}
	else
	{
		ctx.requireShutdownBlock(QStringLiteral("ev_%1").arg(node.id), {
			QStringLiteral("if (%1 != null)").arg(handlerField),
			QStringLiteral("{"),
			QStringLiteral("\t%1 -= %2;").arg(eventMember, handlerField),
			QStringLiteral("\t%1 = null;").arg(handlerField),
			QStringLiteral("}")
		});

		if (enteredPinId == QStringLiteral("unbind"))
		{
			ctx.openBlock(QStringLiteral("if (%1 != null)").arg(handlerField));
			ctx.addLine(QStringLiteral("%1 -= %2;").arg(eventMember, handlerField));
			ctx.addLine(QStringLiteral("%1 = null;").arg(handlerField));
			ctx.closeBlock();
		}
		else
		{
			ctx.openBlock(QStringLiteral("if (%1 != null)").arg(handlerField));
			ctx.addLine(QStringLiteral("%1 -= %2;").arg(eventMember, handlerField));
			ctx.closeBlock();

			ctx.openBlock(QStringLiteral("%1 = (%2) =>").arg(handlerField, lambdaParams.join(QStringLiteral(", "))));
			for (const EvParam &ep : evParams)
				ctx.setScopedOutput(node.id, ep.pinId, ep.localVar);
			ctx.enterCallbackScope();
			ctx.emitFromExecPin(node.id, QStringLiteral("on_event"), 0);
			ctx.leaveCallbackScope();
			ctx.closeBlock(QStringLiteral(";"));
			ctx.addLine(QStringLiteral("%1 += %2;").arg(eventMember, handlerField));
		}
	}

	return true;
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
			emitConditionalFork(
				ctx, cond, trueId, truePin, falseId, falsePin, stopAtNodeId,
				node.id, QStringLiteral("true"), QStringLiteral("false"));
			outContinue = false;
			return true;
		});

	// Sequence (2..32 outputs)
	registry.registerExecEmitter(
		QStringLiteral("core.flow.sequence"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64 stopAtNodeId, bool &outContinue) {
			const int pinCount = std::clamp(node.properties.value(QStringLiteral("pinCount")).toInt(2), 2, 32);
			for (int i = 0; i < pinCount; ++i)
				ctx.emitFromExecPin(node.id, QStringLiteral("then_%1").arg(i), stopAtNodeId);
			outContinue = false;
			return true;
		});

	// Switch on Int
	registry.registerExecEmitter(
		QStringLiteral("core.flow.switch_int"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64 stopAtNodeId, bool &outContinue) {
			const QString selExpr = ctx.resolveInput(node.id, QStringLiteral("selection"));
			const QJsonArray casesArr = node.properties.value(QStringLiteral("cases")).toArray();
			std::vector<SwitchCaseSpec> cases;
			QSet<int> seenInts;
			for (int i = 0; i < casesArr.size(); ++i)
			{
				const int val = casesArr[i].toInt(0);
				if (seenInts.contains(val))
				{
					ctx.addDiagnostic(
						DiagnosticSeverity::Warning,
						node.id,
						QStringLiteral("Switch on Int has duplicate case value %1 (skipped).").arg(val));
					continue;
				}
				seenInts.insert(val);
				cases.push_back({QStringLiteral("case_%1").arg(i), QString::number(val)});
			}
			const auto [defId, defPin] = ctx.nextExecTarget(node.id, QStringLiteral("default"));
			emitSwitchBlock(ctx, node, selExpr, cases, defId, defPin, stopAtNodeId);
			outContinue = false;
			return true;
		});

	// Switch on String
	registry.registerExecEmitter(
		QStringLiteral("core.flow.switch_string"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64 stopAtNodeId, bool &outContinue) {
			const QString rawSel = ctx.resolveInput(node.id, QStringLiteral("selection"));
			const bool caseSensitive = node.properties.value(QStringLiteral("caseSensitive")).toBool(true);
			const QString selExpr = caseSensitive
				? rawSel
				: QStringLiteral("((%1) ?? string.Empty).ToLowerInvariant()").arg(rawSel);

			const QJsonArray casesArr = node.properties.value(QStringLiteral("cases")).toArray();
			std::vector<SwitchCaseSpec> cases;
			QSet<QString> seenKeys;
			for (int i = 0; i < casesArr.size(); ++i)
			{
				QString val = casesArr[i].toString();
				if (!caseSensitive)
					val = val.toLower();
				if (seenKeys.contains(val))
				{
					ctx.addDiagnostic(
						DiagnosticSeverity::Warning,
						node.id,
						QStringLiteral("Switch on String has duplicate case \"%1\" (skipped).").arg(val));
					continue;
				}
				seenKeys.insert(val);
				cases.push_back({QStringLiteral("case_%1").arg(i), escapeCSharpAttributeString(val)});
			}
			const auto [defId, defPin] = ctx.nextExecTarget(node.id, QStringLiteral("default"));
			emitSwitchBlock(ctx, node, selExpr, cases, defId, defPin, stopAtNodeId);
			outContinue = false;
			return true;
		});

	// Switch on Enum
	registry.registerExecEmitter(
		QStringLiteral("core.flow.switch_enum"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64 stopAtNodeId, bool &outContinue) {
			const QString enumTypeId = node.properties.value(QStringLiteral("enumTypeId")).toString();
			const Core::TypeDescriptor *td = ctx.types().findType(enumTypeId);
			if (!td || td->valueEditorKind != QStringLiteral("enum") || td->csharpType.isEmpty())
			{
				ctx.addDiagnostic(
					DiagnosticSeverity::Error,
					node.id,
					QStringLiteral("Switch on Enum has unknown or invalid enum type '%1'").arg(enumTypeId));
				outContinue = false;
				return false;
			}

			const QString selExpr = ctx.resolveInput(node.id, QStringLiteral("selection"));
			const QJsonArray casesArr = node.properties.value(QStringLiteral("cases")).toArray();
			std::vector<SwitchCaseSpec> cases;
			QSet<QString> seenMembers;
			for (int i = 0; i < casesArr.size(); ++i)
			{
				QString member = casesArr[i].toString().trimmed();
				const QString prefix = td->csharpType + QLatin1Char('.');
				if (member.startsWith(prefix))
					member = member.mid(prefix.size());
				if (!isValidCSharpIdentifier(member))
				{
					ctx.addDiagnostic(
						DiagnosticSeverity::Error,
						node.id,
						QStringLiteral("Switch on Enum case '%1' is not a valid enum member identifier").arg(member));
					outContinue = false;
					return false;
				}
				if (seenMembers.contains(member))
				{
					ctx.addDiagnostic(
						DiagnosticSeverity::Warning,
						node.id,
						QStringLiteral("Switch on Enum has duplicate case '%1' (skipped).").arg(member));
					continue;
				}
				seenMembers.insert(member);
				cases.push_back({QStringLiteral("case_%1").arg(i), prefix + member});
			}
			const auto [defId, defPin] = ctx.nextExecTarget(node.id, QStringLiteral("default"));
			emitSwitchBlock(ctx, node, selExpr, cases, defId, defPin, stopAtNodeId);
			outContinue = false;
			return true;
		});

	// Delay & Retriggerable Delay (Unigine.Game IFps loop)
	registry.registerExecEmitter(
		QStringLiteral("core.time.delay"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &enteredPinId, quint64, bool &outContinue) {
			emitDelayNode(ctx, node, enteredPinId, false);
			outContinue = false;
			return true;
		});

	registry.registerExecEmitter(
		QStringLiteral("core.time.retriggerable_delay"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &enteredPinId, quint64, bool &outContinue) {
			emitDelayNode(ctx, node, enteredPinId, true);
			outContinue = false;
			return true;
		});

	// Named Timers (Set Timer / Clear Timer / Is Timer Active)
	registry.registerExecEmitter(
		QStringLiteral("core.time.set_timer"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			ensureNamedTimerRuntime(ctx);
			const QString nameExpr = ctx.resolveInput(node.id, QStringLiteral("name"));
			const QString intervalExpr = ctx.resolveInput(node.id, QStringLiteral("interval"));
			const QString loopExpr = ctx.resolveInput(node.id, QStringLiteral("looping"));

			ctx.openBlock(QStringLiteral("_SetLgTimer(%1, %2, %3, () =>").arg(nameExpr, intervalExpr, loopExpr));
			ctx.enterCallbackScope();
			ctx.emitFromExecPin(node.id, QStringLiteral("on_tick"), 0);
			ctx.leaveCallbackScope();
			ctx.closeBlock(QStringLiteral(");"));
			outContinue = true;
			return true;
		});

	registry.registerExecEmitter(
		QStringLiteral("core.time.clear_timer"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			ensureNamedTimerRuntime(ctx);
			const QString nameExpr = ctx.resolveInput(node.id, QStringLiteral("name"));
			ctx.addLine(QStringLiteral("_ClearLgTimer(%1);").arg(nameExpr));
			outContinue = true;
			return true;
		});

	registry.registerPureEmitter(
		QStringLiteral("core.time.is_timer_active"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &) -> QString {
			ensureNamedTimerRuntime(ctx);
			const QString nameExpr = ctx.resolveInput(node.id, QStringLiteral("name"));
			return QStringLiteral("_IsLgTimerActive(%1)").arg(nameExpr);
		});

	// Event Dispatchers (Call / Bind) & Send Event To Node
	registry.registerExecEmitter(
		QStringLiteral("core.event.call_dispatcher"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			const QString dispRef = node.properties.value(QStringLiteral("dispatcherId")).toString();
			const Core::EventDispatcherDecl *disp = ctx.document().findEventDispatcher(dispRef);
			if (!disp)
			{
				ctx.addDiagnostic(
					DiagnosticSeverity::Error,
					node.id,
					QStringLiteral("Call Event Dispatcher references missing dispatcher '%1'").arg(dispRef));
				outContinue = false;
				return false;
			}
			QStringList args;
			for (const Core::FunctionParam &p : disp->params)
				args << ctx.resolveInput(node.id, p.id);
			ctx.addLine(QStringLiteral("%1?.Invoke(%2);").arg(disp->name, args.join(QStringLiteral(", "))));
			outContinue = true;
			return true;
		});

	registry.registerExecEmitter(
		QStringLiteral("core.event.bind_dispatcher"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &desc, const QString &enteredPinId, quint64, bool &outContinue) {
			if (!emitEventBindNode(ctx, node, desc, enteredPinId, true))
			{
				outContinue = false;
				return false;
			}
			outContinue = (enteredPinId != QStringLiteral("unbind"));
			return true;
		});

	registry.registerExecEmitter(
		QStringLiteral("core.event.send_to_node"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			ctx.requireUsing(QStringLiteral("System.Reflection"));
			ctx.requireHelperMethod(QStringLiteral("_sendNodeEvent"), {
				QStringLiteral("private static void _SendNodeEvent(Node targetNode, string eventName)"),
				QStringLiteral("{"),
				QStringLiteral("\tif (targetNode == null || string.IsNullOrEmpty(eventName))"),
				QStringLiteral("\t\treturn;"),
				QStringLiteral("\tComponent[] comps = ComponentSystem.GetComponents<Component>(targetNode);"),
				QStringLiteral("\tif (comps == null)"),
				QStringLiteral("\t\treturn;"),
				QStringLiteral("\tfor (int i = 0; i < comps.Length; i++)"),
				QStringLiteral("\t{"),
				QStringLiteral("\t\tComponent comp = comps[i];"),
				QStringLiteral("\t\tif (comp == null)"),
				QStringLiteral("\t\t\tcontinue;"),
				QStringLiteral("\t\tMethodInfo mi = comp.GetType().GetMethod(eventName, BindingFlags.Public | BindingFlags.Instance, null, Type.EmptyTypes, null);"),
				QStringLiteral("\t\tif (mi != null)"),
				QStringLiteral("\t\t\tmi.Invoke(comp, null);"),
				QStringLiteral("\t}"),
				QStringLiteral("}")
			});
			const QString targetExpr = ctx.resolveInput(node.id, QStringLiteral("target"));
			const QString nameExpr = ctx.resolveInput(node.id, QStringLiteral("eventName"));
			ctx.addLine(QStringLiteral("_SendNodeEvent(%1, %2);").arg(targetExpr, nameExpr));
			outContinue = true;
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
			ctx.enterLoopScope(node.id);
			ctx.emitFromExecPin(node.id, QStringLiteral("body"), stopAtNodeId);
			ctx.leaveLoopScope(node.id);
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
			ctx.enterLoopScope(node.id);
			ctx.emitFromExecPin(node.id, QStringLiteral("body"), stopAtNodeId);
			ctx.leaveLoopScope(node.id);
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
			emitConditionalFork(
				ctx, localIsA, aId, aPin, bId, bPin, stopAtNodeId,
				node.id, QStringLiteral("a"), QStringLiteral("b"));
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

	// Is Valid (exec branch & pure bool)
	registry.registerExecEmitter(
		QStringLiteral("core.flow.is_valid"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64 stopAtNodeId, bool &outContinue) {
			ensureIsValidHelper(ctx);
			const QString objExpr = ctx.resolveInput(node.id, QStringLiteral("object"));
			const auto [validId, validPin] = ctx.nextExecTarget(node.id, QStringLiteral("valid"));
			const auto [notValidId, notValidPin] = ctx.nextExecTarget(node.id, QStringLiteral("not_valid"));
			emitConditionalFork(
				ctx,
				QStringLiteral("_IsValidObject(%1)").arg(objExpr),
				validId,
				validPin,
				notValidId,
				notValidPin,
				stopAtNodeId,
				node.id,
				QStringLiteral("valid"),
				QStringLiteral("not_valid"));
			outContinue = false;
			return true;
		});

	registry.registerPureEmitter(
		QStringLiteral("core.logic.is_valid"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &) -> QString {
			ensureIsValidHelper(ctx);
			const QString objExpr = ctx.resolveInput(node.id, QStringLiteral("object"));
			return QStringLiteral("_IsValidObject(%1)").arg(objExpr);
		});

	// Cast To (Node subclass or Component on Node/object)
	registry.registerExecEmitter(
		QStringLiteral("core.flow.cast"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64 stopAtNodeId, bool &outContinue) {
			const QString targetTypeId = node.properties.value(QStringLiteral("targetTypeId")).toString().trimmed();
			const Core::TypeDescriptor *td = ctx.types().findType(targetTypeId);
			if (!td || !ctx.types().isReferenceType(targetTypeId) || td->csharpType.isEmpty())
			{
				ctx.addDiagnostic(
					DiagnosticSeverity::Error,
					node.id,
					QStringLiteral("Cast To has invalid or non-reference target type '%1'").arg(targetTypeId));
				outContinue = false;
				return false;
			}

			const QString csType = td->csharpType;
			const QString objExpr = ctx.resolveInput(node.id, QStringLiteral("object"));
			const QString castVar = QStringLiteral("_cast_%1").arg(node.id);

			QString cond;
			if (ctx.types().isSubtypeOf(targetTypeId, QStringLiteral("unigine.component")))
			{
				const QString srcVar = QStringLiteral("_castSrc_%1").arg(node.id);
				const QString nodeVar = QStringLiteral("_castNode_%1").arg(node.id);
				ctx.addLine(QStringLiteral("object %1 = %2;").arg(srcVar, objExpr));
				ctx.addLine(QStringLiteral("%1 %2 = %3 as %1 ?? (%3 is Node %4 && !%4.IsDeleted ? ComponentSystem.GetComponent<%1>(%4) : null);")
					.arg(csType, castVar, srcVar, nodeVar));
				cond = QStringLiteral("%1 != null").arg(castVar);
			}
			else
			{
				ctx.addLine(QStringLiteral("%1 %2 = (%3) as %1;").arg(csType, castVar, objExpr));
				if (ctx.types().isSubtypeOf(targetTypeId, QStringLiteral("unigine.node")))
					cond = QStringLiteral("%1 != null && !%1.IsDeleted").arg(castVar);
				else
					cond = QStringLiteral("%1 != null").arg(castVar);
			}

			ctx.setScopedOutput(node.id, QStringLiteral("result"), castVar);
			const auto [successId, successPin] = ctx.nextExecTarget(node.id, QStringLiteral("success"));
			const auto [failedId, failedPin] = ctx.nextExecTarget(node.id, QStringLiteral("failed"));
			emitConditionalFork(
				ctx, cond, successId, successPin, failedId, failedPin, stopAtNodeId,
				node.id, QStringLiteral("success"), QStringLiteral("failed"));
			outContinue = false;
			return true;
		});

	// Generic Arrays (List<T>) & For Each Loop
	registry.registerPureEmitter(
		QStringLiteral("core.array.make"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &) -> QString {
			ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
			const QString elemTypeId = node.properties.value(QStringLiteral("elementTypeId")).toString().trimmed();
			if (elemTypeId.isEmpty() || ctx.types().isWildcardType(elemTypeId) || !ctx.types().isValidType(elemTypeId) || Core::isArrayTypeId(elemTypeId))
			{
				ctx.addDiagnostic(
					DiagnosticSeverity::Error,
					node.id,
					QStringLiteral("Make Array requires a concrete Element Type"));
				return QStringLiteral("null");
			}
			const QString elemCs = ctx.types().csharpTypeFor(elemTypeId);
			const int itemCount = std::clamp(node.properties.value(QStringLiteral("itemCount")).toInt(2), 0, 32);
			if (itemCount == 0)
				return QStringLiteral("new List<%1>()").arg(elemCs);
			QStringList items;
			items.reserve(itemCount);
			for (int i = 0; i < itemCount; ++i)
				items << ctx.resolveInput(node.id, QStringLiteral("elem_%1").arg(i));
			return QStringLiteral("new List<%1> { %2 }").arg(elemCs, items.join(QStringLiteral(", ")));
		});

	registry.registerExecEmitter(
		QStringLiteral("core.array.for_each"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &enteredPinId, quint64 stopAtNodeId, bool &outContinue) {
			ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
			if (enteredPinId == QStringLiteral("break"))
			{
				if (ctx.isInnermostLoop(node.id))
				{
					ctx.addLine(QStringLiteral("break;"));
					outContinue = false;
					return true;
				}
				ctx.addDiagnostic(
					DiagnosticSeverity::Error,
					node.id,
					QStringLiteral("For Each Break must be called directly inside its own Loop Body (not from callbacks or outer loops)"));
				outContinue = false;
				return false;
			}

			const QString arrExpr = ctx.resolveInput(node.id, QStringLiteral("array"));
			const QString arrVar = QStringLiteral("_arr_%1").arg(node.id);
			const QString idxVar = QStringLiteral("_idx_%1").arg(node.id);
			const QString elemVar = QStringLiteral("_elem_%1").arg(node.id);

			ctx.addLine(QStringLiteral("var %1 = %2;").arg(arrVar, arrExpr));
			ctx.openBlock(QStringLiteral("if (%1 != null)").arg(arrVar));
			ctx.openBlock(QStringLiteral("for (int %1 = 0; %1 < %2.Count; %1++)").arg(idxVar, arrVar));
			ctx.addLine(QStringLiteral("var %1 = %2[%3];").arg(elemVar, arrVar, idxVar));
			ctx.setScopedOutput(node.id, QStringLiteral("index"), idxVar);
			ctx.setScopedOutput(node.id, QStringLiteral("element"), elemVar);
			ctx.enterLoopScope(node.id);
			ctx.emitFromExecPin(node.id, QStringLiteral("body"), stopAtNodeId);
			ctx.leaveLoopScope(node.id);
			ctx.closeBlock();
			ctx.closeBlock();

			outContinue = false;
			ctx.emitFromExecPin(node.id, QStringLiteral("completed"), stopAtNodeId);
			return true;
		});

	registry.registerPureEmitter(
		QStringLiteral("core.array.length"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &) -> QString {
			ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
			const QString arrExpr = ctx.resolveInput(node.id, QStringLiteral("array"));
			return QStringLiteral("((%1)?.Count ?? 0)").arg(arrExpr);
		});

	registry.registerPureEmitter(
		QStringLiteral("core.array.get"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &) -> QString {
			ensureArrayGetHelper(ctx);
			const QString arrExpr = ctx.resolveInput(node.id, QStringLiteral("array"));
			const QString idxExpr = ctx.resolveInput(node.id, QStringLiteral("index"));
			return QStringLiteral("_LgArrayGet(%1, %2)").arg(arrExpr, idxExpr);
		});

	registry.registerExecEmitter(
		QStringLiteral("core.array.set"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			ensureArraySetHelper(ctx);
			const QString arrExpr = ctx.resolveInput(node.id, QStringLiteral("array"));
			const QString idxExpr = ctx.resolveInput(node.id, QStringLiteral("index"));
			const QString itemExpr = ctx.resolveInput(node.id, QStringLiteral("item"));
			ctx.addLine(QStringLiteral("_LgArraySet(%1, %2, %3);").arg(arrExpr, idxExpr, itemExpr));
			outContinue = true;
			return true;
		});

	registry.registerExecEmitter(
		QStringLiteral("core.array.add"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			ensureArrayAddHelper(ctx);
			const QString arrExpr = ctx.resolveInput(node.id, QStringLiteral("array"));
			const QString itemExpr = ctx.resolveInput(node.id, QStringLiteral("item"));
			if (ctx.graph().outgoingWires(node.id, QStringLiteral("index")).empty())
			{
				ctx.addLine(QStringLiteral("_LgArrayAdd(%1, %2);").arg(arrExpr, itemExpr));
			}
			else
			{
				const QString idxVar = makeLocalPinVarName(node.id, QStringLiteral("index"));
				ctx.addLine(QStringLiteral("int %1 = _LgArrayAdd(%2, %3);").arg(idxVar, arrExpr, itemExpr));
				ctx.setScopedOutput(node.id, QStringLiteral("index"), idxVar);
			}
			outContinue = true;
			return true;
		});

	registry.registerExecEmitter(
		QStringLiteral("core.array.remove_at"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			ensureArrayRemoveAtHelper(ctx);
			const QString arrExpr = ctx.resolveInput(node.id, QStringLiteral("array"));
			const QString idxExpr = ctx.resolveInput(node.id, QStringLiteral("index"));
			ctx.addLine(QStringLiteral("_LgArrayRemoveAt(%1, %2);").arg(arrExpr, idxExpr));
			outContinue = true;
			return true;
		});

	registry.registerExecEmitter(
		QStringLiteral("core.array.remove_item"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
			const QString arrExpr = ctx.resolveInput(node.id, QStringLiteral("array"));
			const QString itemExpr = ctx.resolveInput(node.id, QStringLiteral("item"));
			if (ctx.graph().outgoingWires(node.id, QStringLiteral("removed")).empty())
			{
				ctx.addLine(QStringLiteral("(%1)?.Remove(%2);").arg(arrExpr, itemExpr));
			}
			else
			{
				const QString remVar = makeLocalPinVarName(node.id, QStringLiteral("removed"));
				ctx.addLine(QStringLiteral("bool %1 = ((%2)?.Remove(%3) ?? false);").arg(remVar, arrExpr, itemExpr));
				ctx.setScopedOutput(node.id, QStringLiteral("removed"), remVar);
			}
			outContinue = true;
			return true;
		});

	registry.registerPureEmitter(
		QStringLiteral("core.array.contains"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &) -> QString {
			ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
			const QString arrExpr = ctx.resolveInput(node.id, QStringLiteral("array"));
			const QString itemExpr = ctx.resolveInput(node.id, QStringLiteral("item"));
			return QStringLiteral("((%1)?.Contains(%2) ?? false)").arg(arrExpr, itemExpr);
		});

	registry.registerPureEmitter(
		QStringLiteral("core.array.find"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &) -> QString {
			ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
			const QString arrExpr = ctx.resolveInput(node.id, QStringLiteral("array"));
			const QString itemExpr = ctx.resolveInput(node.id, QStringLiteral("item"));
			return QStringLiteral("((%1)?.IndexOf(%2) ?? -1)").arg(arrExpr, itemExpr);
		});

	registry.registerExecEmitter(
		QStringLiteral("core.array.clear"),
		[](CSharpEmitContext &ctx, const Core::NodeInstance &node, const Core::NodeDescriptor &, const QString &, quint64, bool &outContinue) {
			ctx.requireUsing(QStringLiteral("System.Collections.Generic"));
			const QString arrExpr = ctx.resolveInput(node.id, QStringLiteral("array"));
			ctx.addLine(QStringLiteral("(%1)?.Clear();").arg(arrExpr));
			outContinue = true;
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
			if (ctx.inCallbackScope() && !g.isEventGraph && !g.outputs.empty())
			{
				ctx.addDiagnostic(
					DiagnosticSeverity::Error,
					node.id,
					QStringLiteral("Cannot return a value from inside a Delay, Timer, or Event callback"));
				outContinue = false;
				return false;
			}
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
					const QString csType = ctx.types().csharpTypeFor(outP.typeId);
					const QString varName = makeLocalPinVarName(node.id, outP.id);
					ctx.addLine(QStringLiteral("%1 %2 = %3;").arg(csType, varName, callExpr));
					ctx.setScopedOutput(node.id, outP.id, varName);
				}
			}
			else
			{
				for (const Core::FunctionParam &outP : target->outputs)
				{
					const QString csType = ctx.types().csharpTypeFor(outP.typeId);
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
	return compile(doc, types, catalog, CompileOptions{});
}

CompileResult CSharpComponentBackend::compile(
	const Core::BlueprintDocument &doc,
	const Core::TypeRegistry &types,
	const Core::NodeCatalog &catalog,
	const CompileOptions &options) const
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

	QStringList extraUsings;
	QSet<QString> seenUsings = {QStringLiteral("System"), QStringLiteral("Unigine")};
	auto ensureCollectionsUsing = [&]() {
		const QString ns = QStringLiteral("System.Collections.Generic");
		if (!seenUsings.contains(ns))
		{
			seenUsings.insert(ns);
			extraUsings << ns;
		}
	};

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

		if (Core::isArrayTypeId(v.typeId))
			ensureCollectionsUsing();
		if (!types.isValidType(v.typeId))
		{
			res.diagnostics.push_back(CompileDiagnostic{
				DiagnosticSeverity::Error,
				0,
				{},
				QStringLiteral("Unknown variable type '%1' on variable '%2'").arg(v.typeId, v.name)
			});
		}
	}

	QSet<QString> seenMethodNames;
	QSet<QString> seenDispatcherNames;

	for (const Core::EventDispatcherDecl &d : doc.eventDispatchers)
	{
		if (!isValidCSharpIdentifier(d.name))
		{
			res.diagnostics.push_back(CompileDiagnostic{
				DiagnosticSeverity::Error,
				0,
				{},
				QStringLiteral("Invalid event dispatcher identifier '%1'").arg(d.name)
			});
		}
		else if (seenVarNames.contains(d.name) || seenDispatcherNames.contains(d.name))
		{
			res.diagnostics.push_back(CompileDiagnostic{
				DiagnosticSeverity::Error,
				0,
				{},
				QStringLiteral("Duplicate member or event dispatcher name '%1'").arg(d.name)
			});
		}
		seenDispatcherNames.insert(d.name);

		QSet<QString> seenParamNames;
		for (const Core::FunctionParam &p : d.params)
		{
			if (!isValidCSharpIdentifier(p.name))
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					0,
					{},
					QStringLiteral("Event dispatcher '%1' has invalid parameter name '%2'").arg(d.name, p.name)
				});
			}
			if (seenParamNames.contains(p.name))
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					0,
					{},
					QStringLiteral("Event dispatcher '%1' has duplicate parameter name '%2'").arg(d.name, p.name)
				});
			}
			seenParamNames.insert(p.name);
			if (!types.isValidType(p.typeId))
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					0,
					{},
					QStringLiteral("Event dispatcher '%1' parameter '%2' uses unknown type '%3'").arg(d.name, p.name, p.typeId)
				});
			}
			else if (Core::isArrayTypeId(p.typeId))
			{
				ensureCollectionsUsing();
			}
		}
	}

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
			else if (seenMethodNames.contains(graph.name) || seenVarNames.contains(graph.name) || seenDispatcherNames.contains(graph.name))
			{
				res.diagnostics.push_back(CompileDiagnostic{
					DiagnosticSeverity::Error,
					0,
					{},
					QStringLiteral("Duplicate function/member name '%1'").arg(graph.name),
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
					if (!types.isValidType(p.typeId))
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
					else if (Core::isArrayTypeId(p.typeId))
					{
						ensureCollectionsUsing();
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
			else if (node.descriptorId == QStringLiteral("core.event.call_dispatcher") ||
				node.descriptorId == QStringLiteral("core.event.bind_dispatcher"))
			{
				const QString dispRef = node.properties.value(QStringLiteral("dispatcherId")).toString();
				if (!doc.findEventDispatcher(dispRef))
				{
					res.diagnostics.push_back(CompileDiagnostic{
						DiagnosticSeverity::Error,
						node.id,
						{},
						QStringLiteral("Event dispatcher node references missing dispatcher '%1'").arg(dispRef),
						graph.id
					});
				}
			}
			else if (node.descriptorId == QStringLiteral("core.flow.switch_enum"))
			{
				const QString enumTypeId = node.properties.value(QStringLiteral("enumTypeId")).toString();
				const Core::TypeDescriptor *td = types.findType(enumTypeId);
				if (!td || td->valueEditorKind != QStringLiteral("enum") || td->csharpType.isEmpty())
				{
					res.diagnostics.push_back(CompileDiagnostic{
						DiagnosticSeverity::Error,
						node.id,
						{},
						QStringLiteral("Switch on Enum has unknown or invalid enum type '%1'").arg(enumTypeId),
						graph.id
					});
				}
			}
			else if (node.descriptorId == QStringLiteral("core.flow.cast"))
			{
				const QString targetTypeId = node.properties.value(QStringLiteral("targetTypeId")).toString().trimmed();
				const Core::TypeDescriptor *td = types.findType(targetTypeId);
				if (!td || !types.isReferenceType(targetTypeId) || td->csharpType.isEmpty())
				{
					res.diagnostics.push_back(CompileDiagnostic{
						DiagnosticSeverity::Error,
						node.id,
						{},
						QStringLiteral("Cast To has invalid or non-reference target type '%1'").arg(targetTypeId),
						graph.id
					});
				}
			}
			else if (Core::isGenericArrayNodeId(node.descriptorId))
			{
				ensureCollectionsUsing();
				if (node.descriptorId == QStringLiteral("core.array.make"))
				{
					const QString elemTypeId = node.properties.value(QStringLiteral("elementTypeId")).toString().trimmed();
					if (elemTypeId.isEmpty() || types.isWildcardType(elemTypeId) || !types.isValidType(elemTypeId) || Core::isArrayTypeId(elemTypeId))
					{
						res.diagnostics.push_back(CompileDiagnostic{
							DiagnosticSeverity::Error,
							node.id,
							{},
							QStringLiteral("Make Array requires a concrete Element Type"),
							graph.id
						});
					}
				}
				else if (graph.incomingWires(node.id, QStringLiteral("array")).empty())
				{
					res.diagnostics.push_back(CompileDiagnostic{
						DiagnosticSeverity::Error,
						node.id,
						QStringLiteral("array"),
						QStringLiteral("%1 requires a connected Array input").arg(desc->title),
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
	std::vector<QStringList> helperMethods;
	QSet<QString> emittedHelperKeys;
	std::vector<QStringList> timerTickBlocks;
	QSet<QString> emittedTimerTickKeys;
	std::vector<QStringList> shutdownBlocks;
	QSet<QString> emittedShutdownKeys;
	std::vector<QStringList> methodBlocks;
	int updateMethodIdx = -1;
	int shutdownMethodIdx = -1;
	const int classMemberIndent = doc.namespaceName.isEmpty() ? 1 : 2;
	const QString classIndent(classMemberIndent - 1, QLatin1Char('\t'));
	const QString memberIndent(classMemberIndent, QLatin1Char('\t'));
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
				const QString access = (entry->descriptorId == QStringLiteral("core.event.custom"))
					? sanitizeAccessModifier(entry->properties.value(QStringLiteral("accessModifier")).toString(QStringLiteral("public")))
					: QStringLiteral("private");

				CompilerSession session(
					doc, graph, types, catalog, m_emitters, res.diagnostics,
					extraFields, emittedFieldKeys,
					extraUsings, seenUsings,
					helperMethods, emittedHelperKeys,
					timerTickBlocks, emittedTimerTickKeys,
					shutdownBlocks, emittedShutdownKeys,
					options);
				session.setIndentLevel(classMemberIndent);
				session.openBlock(QStringLiteral("%1 void %2(%3)").arg(access, methodName, params));

				if (options.enableDebugInstrumentation)
				{
					session.addLine(QStringLiteral("_LgTrace(%1, 0UL, \"\", %2UL, \"\");")
						.arg(escapeCSharpAttributeString(graph.id))
						.arg(entry->id));
				}

				const auto pins = doc.resolveNodePins(*entry, catalog, &graph);
				const QString outExec = firstExecOutPinId(pins);
				session.emitFromExecPin(entry->id, outExec);

				session.closeBlock();
				if (methodName == QStringLiteral("Update") && updateMethodIdx < 0)
					updateMethodIdx = static_cast<int>(methodBlocks.size());
				else if (methodName == QStringLiteral("Shutdown") && shutdownMethodIdx < 0)
					shutdownMethodIdx = static_cast<int>(methodBlocks.size());
				methodBlocks.push_back(session.lines());
			}
			continue;
		}

		// User-defined function graph
		const QString access = sanitizeAccessModifier(graph.accessModifier);
		QString retType = QStringLiteral("void");
		if (graph.outputs.size() == 1)
			retType = types.csharpTypeFor(graph.outputs[0].typeId);

		QStringList paramDecls;
		for (const Core::FunctionParam &p : graph.inputs)
			paramDecls << QStringLiteral("%1 %2").arg(types.csharpTypeFor(p.typeId), p.name);
		if (graph.outputs.size() >= 2)
		{
			for (const Core::FunctionParam &p : graph.outputs)
				paramDecls << QStringLiteral("out %1 %2").arg(types.csharpTypeFor(p.typeId), p.name);
		}

		CompilerSession session(
			doc, graph, types, catalog, m_emitters, res.diagnostics,
			extraFields, emittedFieldKeys,
			extraUsings, seenUsings,
			helperMethods, emittedHelperKeys,
			timerTickBlocks, emittedTimerTickKeys,
			shutdownBlocks, emittedShutdownKeys,
			options);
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
				if (options.enableDebugInstrumentation && entryNode)
				{
					session.addLine(QStringLiteral("_LgTrace(%1, 0UL, \"\", %2UL, \"\");")
						.arg(escapeCSharpAttributeString(graph.id))
						.arg(entryNode->id));
				}
				const QString expr = session.resolveInput(returnNode->id, graph.outputs[0].id);
				session.addLine(QStringLiteral("return %1;").arg(expr));
			}
		}
		else
		{
			if (entryNode)
			{
				if (options.enableDebugInstrumentation)
				{
					session.addLine(QStringLiteral("_LgTrace(%1, 0UL, \"\", %2UL, \"\");")
						.arg(escapeCSharpAttributeString(graph.id))
						.arg(entryNode->id));
				}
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

	if (!timerTickBlocks.empty())
	{
		if (updateMethodIdx >= 0)
		{
			methodBlocks[static_cast<size_t>(updateMethodIdx)].insert(2, methodBodyIndent + QStringLiteral("_TickTimers();"));
		}
		else
		{
			QStringList upd;
			upd << (memberIndent + QStringLiteral("private void Update()"))
				<< (memberIndent + QStringLiteral("{"))
				<< (methodBodyIndent + QStringLiteral("_TickTimers();"))
				<< (memberIndent + QStringLiteral("}"));
			methodBlocks.push_back(upd);
		}

		QStringList tickMethod;
		tickMethod << (memberIndent + QStringLiteral("private void _TickTimers()"))
				   << (memberIndent + QStringLiteral("{"))
				   << (methodBodyIndent + QStringLiteral("float _dt = Game.IFps;"));
		for (const QStringList &block : timerTickBlocks)
		{
			for (const QString &line : block)
				tickMethod << (line.isEmpty() ? QString() : (methodBodyIndent + line));
		}
		tickMethod << (memberIndent + QStringLiteral("}"));
		methodBlocks.push_back(tickMethod);
	}

	if (!shutdownBlocks.empty())
	{
		if (shutdownMethodIdx >= 0)
		{
			methodBlocks[static_cast<size_t>(shutdownMethodIdx)].insert(2, methodBodyIndent + QStringLiteral("_UnbindAllEvents();"));
		}
		else
		{
			QStringList sd;
			sd << (memberIndent + QStringLiteral("private void Shutdown()"))
			   << (memberIndent + QStringLiteral("{"))
			   << (methodBodyIndent + QStringLiteral("_UnbindAllEvents();"))
			   << (memberIndent + QStringLiteral("}"));
			methodBlocks.push_back(sd);
		}

		QStringList unbindMethod;
		unbindMethod << (memberIndent + QStringLiteral("private void _UnbindAllEvents()"))
					 << (memberIndent + QStringLiteral("{"));
		for (const QStringList &block : shutdownBlocks)
		{
			for (const QString &line : block)
				unbindMethod << (line.isEmpty() ? QString() : (methodBodyIndent + line));
		}
		unbindMethod << (memberIndent + QStringLiteral("}"));
		methodBlocks.push_back(unbindMethod);
	}

	if (options.enableDebugInstrumentation)
	{
		for (const QString &ns : {
				 QStringLiteral("System.Collections.Generic"),
				 QStringLiteral("System.IO"),
				 QStringLiteral("System.Net"),
				 QStringLiteral("System.Net.Sockets"),
				 QStringLiteral("System.Text")})
		{
			if (!seenUsings.contains(ns))
			{
				seenUsings.insert(ns);
				extraUsings << ns;
			}
		}

		if (shutdownMethodIdx >= 0)
		{
			QStringList &sdBlock = methodBlocks[static_cast<size_t>(shutdownMethodIdx)];
			const int insertIdx = std::max(0, static_cast<int>(sdBlock.size()) - 1);
			sdBlock.insert(insertIdx, methodBodyIndent + QStringLiteral("_LgDbgClose();"));
		}
		else
		{
			QStringList sd;
			sd << (memberIndent + QStringLiteral("private void Shutdown()"))
			   << (memberIndent + QStringLiteral("{"))
			   << (methodBodyIndent + QStringLiteral("_LgDbgClose();"))
			   << (memberIndent + QStringLiteral("}"));
			methodBlocks.push_back(std::move(sd));
		}

		auto addDbgField = [&](const QString &key, const QString &decl) {
			if (!emittedFieldKeys.contains(key))
			{
				emittedFieldKeys.insert(key);
				extraFields.emplace_back(key, decl);
			}
		};
		const quint16 dbgPort = (options.debugPort == 0) ? 47891 : options.debugPort;
		addDbgField(QStringLiteral("_LG_DBG_PORT"), QStringLiteral("private const int _LG_DBG_PORT = %1;").arg(dbgPort));
		addDbgField(QStringLiteral("_lgDbgRetryAtMs"), QStringLiteral("private static long _lgDbgRetryAtMs = 0;"));
		addDbgField(QStringLiteral("_lgDbgClient"), QStringLiteral("private TcpClient _lgDbgClient = null;"));
		addDbgField(QStringLiteral("_lgDbgStream"), QStringLiteral("private NetworkStream _lgDbgStream = null;"));
		addDbgField(QStringLiteral("_lgDbgBreakpoints"), QStringLiteral("private readonly HashSet<string> _lgDbgBreakpoints = new HashSet<string>();"));
		addDbgField(QStringLiteral("_lgDbgLastSent"), QStringLiteral("private readonly Dictionary<string, long> _lgDbgLastSent = new Dictionary<string, long>();"));
		addDbgField(QStringLiteral("_lgDbgRxBuf"), QStringLiteral("private readonly StringBuilder _lgDbgRxBuf = new StringBuilder();"));
		addDbgField(QStringLiteral("_lgDbgRxChunk"), QStringLiteral("private readonly byte[] _lgDbgRxChunk = new byte[512];"));
		addDbgField(QStringLiteral("_lgDbgStepping"), QStringLiteral("private bool _lgDbgStepping = false;"));

		const QString escapedClass = escapeCSharpAttributeString(doc.className);
		QStringList dbgHelpers = {
			QStringLiteral("private static string _LgDbgEsc(string s)"),
			QStringLiteral("{"),
			QStringLiteral("\tif (string.IsNullOrEmpty(s))"),
			QStringLiteral("\t\treturn \"\";"),
			QStringLiteral("\treturn s.Replace(\"\\\\\", \"\\\\\\\\\").Replace(\"\\\"\", \"\\\\\\\"\").Replace(\"\\r\", \"\\\\r\").Replace(\"\\n\", \"\\\\n\").Replace(\"\\t\", \"\\\\t\");"),
			QStringLiteral("}"),
			QString(),
			QStringLiteral("private static string _LgDbgFmt(object val)"),
			QStringLiteral("{"),
			QStringLiteral("\tif (val == null)"),
			QStringLiteral("\t\treturn \"null\";"),
			QStringLiteral("\tif (val is Node n)"),
			QStringLiteral("\t{"),
			QStringLiteral("\t\tif (n.IsDeleted)"),
			QStringLiteral("\t\t\treturn \"<Deleted Node>\";"),
			QStringLiteral("\t\treturn string.IsNullOrEmpty(n.Name) ? (\"Node#\" + n.ID) : (n.Name + \"#\" + n.ID);"),
			QStringLiteral("\t}"),
			QStringLiteral("\tif (val is Component c)"),
			QStringLiteral("\t{"),
			QStringLiteral("\t\tif (c.node == null || c.node.IsDeleted)"),
			QStringLiteral("\t\t\treturn \"<Invalid Component>\";"),
			QStringLiteral("\t\treturn c.GetType().Name + \"@\" + (string.IsNullOrEmpty(c.node.Name) ? c.node.ID.ToString() : c.node.Name);"),
			QStringLiteral("\t}"),
			QStringLiteral("\tif (val is string str)"),
			QStringLiteral("\t{"),
			QStringLiteral("\t\tif (str.Length > 60)"),
			QStringLiteral("\t\t\tstr = str.Substring(0, 57) + \"...\";"),
			QStringLiteral("\t\treturn \"\\\"\" + str + \"\\\"\";"),
			QStringLiteral("\t}"),
			QStringLiteral("\tif (val is System.Collections.ICollection col)"),
			QStringLiteral("\t\treturn \"[\" + col.Count + \" items]\";"),
			QStringLiteral("\tstring txt = System.Convert.ToString(val, System.Globalization.CultureInfo.InvariantCulture) ?? \"null\";"),
			QStringLiteral("\tif (txt.Length > 64)"),
			QStringLiteral("\t\ttxt = txt.Substring(0, 61) + \"...\";"),
			QStringLiteral("\treturn txt;"),
			QStringLiteral("}"),
			QString(),
			QStringLiteral("private string _LgDbgVarsJson()"),
			QStringLiteral("{")
		};
		if (doc.variables.empty())
		{
			dbgHelpers << QStringLiteral("\treturn string.Empty;");
		}
		else
		{
			dbgHelpers << QStringLiteral("\tStringBuilder sb = new StringBuilder();");
			for (size_t vi = 0; vi < doc.variables.size(); ++vi)
			{
				const QString &vname = doc.variables[vi].name;
				if (vi > 0)
					dbgHelpers << QStringLiteral("\tsb.Append(',');");
				dbgHelpers << QStringLiteral("\tsb.Append(%1).Append(':').Append('\"').Append(_LgDbgEsc(_LgDbgFmt(%2))).Append('\"');")
					.arg(escapeCSharpAttributeString(QStringLiteral("\"%1\"").arg(vname)), vname);
			}
			dbgHelpers << QStringLiteral("\treturn sb.ToString();");
		}
		dbgHelpers << QStringLiteral("}")
				   << QString()
				   << QStringLiteral("private long _LgDbgInstanceId()")
				   << QStringLiteral("{")
				   << QStringLiteral("\treturn (node != null && !node.IsDeleted) ? (long)node.ID : (long)GetHashCode();")
				   << QStringLiteral("}")
				   << QString()
				   << QStringLiteral("private string _LgDbgNodeName()")
				   << QStringLiteral("{")
				   << QStringLiteral("\treturn (node != null && !node.IsDeleted && !string.IsNullOrEmpty(node.Name)) ? node.Name : \"<Node>\";")
				   << QStringLiteral("}")
				   << QString()
				   << QStringLiteral("private bool _LgDbgEnsureConnected()")
				   << QStringLiteral("{")
				   << QStringLiteral("\tif (_lgDbgStream != null && _lgDbgClient != null && _lgDbgClient.Connected)")
				   << QStringLiteral("\t\treturn true;")
				   << QStringLiteral("\tlong now = Environment.TickCount64;")
				   << QStringLiteral("\tif (now < _lgDbgRetryAtMs)")
				   << QStringLiteral("\t\treturn false;")
				   << QStringLiteral("\tTcpClient client = null;")
				   << QStringLiteral("\ttry")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\tclient = new TcpClient();")
				   << QStringLiteral("\t\tclient.NoDelay = true;")
				   << QStringLiteral("\t\tif (!client.ConnectAsync(IPAddress.Loopback, _LG_DBG_PORT).Wait(60) || !client.Connected)")
				   << QStringLiteral("\t\t{")
				   << QStringLiteral("\t\t\ttry { client.Close(); } catch { }")
				   << QStringLiteral("\t\t\t_lgDbgRetryAtMs = now + 2500;")
				   << QStringLiteral("\t\t\treturn false;")
				   << QStringLiteral("\t\t}")
				   << QStringLiteral("\t\t_lgDbgClient = client;")
				   << QStringLiteral("\t\t_lgDbgStream = client.GetStream();")
				   << QStringLiteral("\t\t_lgDbgRxBuf.Clear();")
				   << QStringLiteral("\t\tif (Engine.BackgroundUpdate == Engine.BACKGROUND_UPDATE.BACKGROUND_UPDATE_DISABLED)")
				   << QStringLiteral("\t\t\tEngine.BackgroundUpdate = Engine.BACKGROUND_UPDATE.BACKGROUND_UPDATE_RENDER_NON_MINIMIZED;")
				   << QStringLiteral("\t\t_LgDbgSendLine(\"{\\\"t\\\":\\\"hello\\\",\\\"c\\\":\" + %1 + \",\\\"i\\\":\" + _LgDbgInstanceId() + \",\\\"n\\\":\\\"\" + _LgDbgEsc(_LgDbgNodeName()) + \"\\\"}\");").arg(escapeCSharpAttributeString(escapedClass))
				   << QStringLiteral("\t\tbool dummy = false;")
				   << QStringLiteral("\t\t_LgDbgReadLines(true, 25, ref dummy);")
				   << QStringLiteral("\t\treturn _lgDbgStream != null;")
				   << QStringLiteral("\t}")
				   << QStringLiteral("\tcatch")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\ttry { client?.Close(); } catch { }")
				   << QStringLiteral("\t\t_LgDbgClose();")
				   << QStringLiteral("\t\t_lgDbgRetryAtMs = now + 2500;")
				   << QStringLiteral("\t\treturn false;")
				   << QStringLiteral("\t}")
				   << QStringLiteral("}")
				   << QString()
				   << QStringLiteral("private void _LgDbgSendLine(string line)")
				   << QStringLiteral("{")
				   << QStringLiteral("\tif (_lgDbgStream == null || string.IsNullOrEmpty(line))")
				   << QStringLiteral("\t\treturn;")
				   << QStringLiteral("\ttry")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\tbyte[] bytes = Encoding.UTF8.GetBytes(line + \"\\n\");")
				   << QStringLiteral("\t\t_lgDbgStream.Write(bytes, 0, bytes.Length);")
				   << QStringLiteral("\t}")
				   << QStringLiteral("\tcatch")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\t_LgDbgClose();")
				   << QStringLiteral("\t\t_lgDbgRetryAtMs = Environment.TickCount64 + 2500;")
				   << QStringLiteral("\t}")
				   << QStringLiteral("}")
				   << QString()
				   << QStringLiteral("private void _LgDbgHandleCmd(string cmd, ref bool resumeNow)")
				   << QStringLiteral("{")
				   << QStringLiteral("\tif (string.IsNullOrEmpty(cmd))")
				   << QStringLiteral("\t\treturn;")
				   << QStringLiteral("\tif (cmd == \"CONTINUE\")")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\t_lgDbgStepping = false;")
				   << QStringLiteral("\t\tresumeNow = true;")
				   << QStringLiteral("\t}")
				   << QStringLiteral("\telse if (cmd == \"STEP\")")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\t_lgDbgStepping = true;")
				   << QStringLiteral("\t\tresumeNow = true;")
				   << QStringLiteral("\t}")
				   << QStringLiteral("\telse if (cmd == \"BPS\" || cmd.StartsWith(\"BPS \", StringComparison.Ordinal))")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\t_lgDbgBreakpoints.Clear();")
				   << QStringLiteral("\t\tstring list = cmd.Length > 4 ? cmd.Substring(4) : string.Empty;")
				   << QStringLiteral("\t\tstring[] parts = list.Split(',');")
				   << QStringLiteral("\t\tfor (int i = 0; i < parts.Length; i++)")
				   << QStringLiteral("\t\t{")
				   << QStringLiteral("\t\t\tstring k = parts[i].Trim();")
				   << QStringLiteral("\t\t\tif (k.Length > 0)")
				   << QStringLiteral("\t\t\t\t_lgDbgBreakpoints.Add(k);")
				   << QStringLiteral("\t\t}")
				   << QStringLiteral("\t}")
				   << QStringLiteral("}")
				   << QString()
				   << QStringLiteral("private bool _LgDbgReadLines(bool blocking, int timeoutMs, ref bool resumeNow)")
				   << QStringLiteral("{")
				   << QStringLiteral("\tif (_lgDbgStream == null)")
				   << QStringLiteral("\t\treturn false;")
				   << QStringLiteral("\ttry")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\tbool first = true;")
				   << QStringLiteral("\t\twhile (_lgDbgStream != null)")
				   << QStringLiteral("\t\t{")
				   << QStringLiteral("\t\t\tif (!blocking || !first)")
				   << QStringLiteral("\t\t\t{")
				   << QStringLiteral("\t\t\t\tif (!_lgDbgStream.DataAvailable)")
				   << QStringLiteral("\t\t\t\t\tbreak;")
				   << QStringLiteral("\t\t\t}")
				   << QStringLiteral("\t\t\t_lgDbgStream.ReadTimeout = blocking ? timeoutMs : 1;")
				   << QStringLiteral("\t\t\tint n = _lgDbgStream.Read(_lgDbgRxChunk, 0, _lgDbgRxChunk.Length);")
				   << QStringLiteral("\t\t\tfirst = false;")
				   << QStringLiteral("\t\t\tif (n <= 0)")
				   << QStringLiteral("\t\t\t{")
				   << QStringLiteral("\t\t\t\t_LgDbgClose();")
				   << QStringLiteral("\t\t\t\tresumeNow = true;")
				   << QStringLiteral("\t\t\t\treturn false;")
				   << QStringLiteral("\t\t\t}")
				   << QStringLiteral("\t\t\t_lgDbgRxBuf.Append(Encoding.UTF8.GetString(_lgDbgRxChunk, 0, n));")
				   << QStringLiteral("\t\t\twhile (true)")
				   << QStringLiteral("\t\t\t{")
				   << QStringLiteral("\t\t\t\tstring acc = _lgDbgRxBuf.ToString();")
				   << QStringLiteral("\t\t\t\tint nl = acc.IndexOf('\\n');")
				   << QStringLiteral("\t\t\t\tif (nl < 0)")
				   << QStringLiteral("\t\t\t\t\tbreak;")
				   << QStringLiteral("\t\t\t\tstring line = acc.Substring(0, nl).TrimEnd('\\r');")
				   << QStringLiteral("\t\t\t\t_lgDbgRxBuf.Remove(0, nl + 1);")
				   << QStringLiteral("\t\t\t\t_LgDbgHandleCmd(line, ref resumeNow);")
				   << QStringLiteral("\t\t\t}")
				   << QStringLiteral("\t\t}")
				   << QStringLiteral("\t\treturn true;")
				   << QStringLiteral("\t}")
				   << QStringLiteral("\tcatch (IOException)")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\treturn true;")
				   << QStringLiteral("\t}")
				   << QStringLiteral("\tcatch")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\t_LgDbgClose();")
				   << QStringLiteral("\t\tresumeNow = true;")
				   << QStringLiteral("\t\treturn false;")
				   << QStringLiteral("\t}")
				   << QStringLiteral("}")
				   << QString()
				   << QStringLiteral("private void _LgTraceWire(string graphId, ulong fromNode, string fromPin, ulong toNode, string toPin)")
				   << QStringLiteral("{")
				   << QStringLiteral("\tif (!_LgDbgEnsureConnected())")
				   << QStringLiteral("\t\treturn;")
				   << QStringLiteral("\tlong now = Environment.TickCount64;")
				   << QStringLiteral("\tstring key = graphId + \":\" + fromNode + \":\" + fromPin + \"->\" + toNode + \":\" + toPin;")
				   << QStringLiteral("\tif (_lgDbgLastSent.TryGetValue(key, out long prev) && (now - prev) < 50)")
				   << QStringLiteral("\t\treturn;")
				   << QStringLiteral("\t_lgDbgLastSent[key] = now;")
				   << QStringLiteral("\t_LgDbgSendLine(\"{\\\"t\\\":\\\"exec\\\",\\\"c\\\":\" + %1 + \",\\\"i\\\":\" + _LgDbgInstanceId() + \",\\\"g\\\":\\\"\" + _LgDbgEsc(graphId) + \"\\\",\\\"fn\\\":\" + fromNode + \",\\\"fp\\\":\\\"\" + _LgDbgEsc(fromPin) + \"\\\",\\\"tn\\\":\" + toNode + \",\\\"tp\\\":\\\"\" + _LgDbgEsc(toPin) + \"\\\"}\");").arg(escapeCSharpAttributeString(escapedClass))
				   << QStringLiteral("}")
				   << QString()
				   << QStringLiteral("private void _LgTrace(string graphId, ulong fromNode, string fromPin, ulong toNode, string toPin)")
				   << QStringLiteral("{")
				   << QStringLiteral("\tif (!_LgDbgEnsureConnected())")
				   << QStringLiteral("\t\treturn;")
				   << QStringLiteral("\tbool dummy = false;")
				   << QStringLiteral("\t_LgDbgReadLines(false, 0, ref dummy);")
				   << QStringLiteral("\tbool shouldPause = _lgDbgStepping || _lgDbgBreakpoints.Contains(graphId + \":\" + toNode);")
				   << QStringLiteral("\tlong now = Environment.TickCount64;")
				   << QStringLiteral("\tstring key = graphId + \":\" + fromNode + \":\" + fromPin + \"->\" + toNode + \":\" + toPin;")
				   << QStringLiteral("\tif (shouldPause || !_lgDbgLastSent.TryGetValue(key, out long prev) || (now - prev) >= 50)")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\t_lgDbgLastSent[key] = now;")
				   << QStringLiteral("\t\t_LgDbgSendLine(\"{\\\"t\\\":\\\"exec\\\",\\\"c\\\":\" + %1 + \",\\\"i\\\":\" + _LgDbgInstanceId() + \",\\\"g\\\":\\\"\" + _LgDbgEsc(graphId) + \"\\\",\\\"fn\\\":\" + fromNode + \",\\\"fp\\\":\\\"\" + _LgDbgEsc(fromPin) + \"\\\",\\\"tn\\\":\" + toNode + \",\\\"tp\\\":\\\"\" + _LgDbgEsc(toPin) + \"\\\"}\");").arg(escapeCSharpAttributeString(escapedClass))
				   << QStringLiteral("\t}")
				   << QStringLiteral("\tif (shouldPause)")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\t_lgDbgStepping = false;")
				   << QStringLiteral("\t\t_LgDbgSendLine(\"{\\\"t\\\":\\\"paused\\\",\\\"c\\\":\" + %1 + \",\\\"i\\\":\" + _LgDbgInstanceId() + \",\\\"n\\\":\\\"\" + _LgDbgEsc(_LgDbgNodeName()) + \"\\\",\\\"g\\\":\\\"\" + _LgDbgEsc(graphId) + \"\\\",\\\"id\\\":\" + toNode + \",\\\"vars\\\":{\" + _LgDbgVarsJson() + \"}}\");").arg(escapeCSharpAttributeString(escapedClass))
				   << QStringLiteral("\t\tbool resumeNow = false;")
				   << QStringLiteral("\t\twhile (!resumeNow && _lgDbgStream != null)")
				   << QStringLiteral("\t\t\t_LgDbgReadLines(true, 200, ref resumeNow);")
				   << QStringLiteral("\t}")
				   << QStringLiteral("}")
				   << QString()
				   << QStringLiteral("private void _LgDbgClose()")
				   << QStringLiteral("{")
				   << QStringLiteral("\tif (_lgDbgStream != null)")
				   << QStringLiteral("\t{")
				   << QStringLiteral("\t\ttry")
				   << QStringLiteral("\t\t{")
				   << QStringLiteral("\t\t\tbyte[] bye = Encoding.UTF8.GetBytes(\"{\\\"t\\\":\\\"bye\\\",\\\"c\\\":\" + %1 + \",\\\"i\\\":\" + _LgDbgInstanceId() + \"}\\n\");").arg(escapeCSharpAttributeString(escapedClass))
				   << QStringLiteral("\t\t\t_lgDbgStream.Write(bye, 0, bye.Length);")
				   << QStringLiteral("\t\t\t_lgDbgStream.Flush();")
				   << QStringLiteral("\t\t}")
				   << QStringLiteral("\t\tcatch { }")
				   << QStringLiteral("\t}")
				   << QStringLiteral("\ttry { _lgDbgStream?.Dispose(); } catch { }")
				   << QStringLiteral("\ttry { _lgDbgClient?.Dispose(); } catch { }")
				   << QStringLiteral("\t_lgDbgStream = null;")
				   << QStringLiteral("\t_lgDbgClient = null;")
				   << QStringLiteral("\t_lgDbgStepping = false;")
				   << QStringLiteral("\t_lgDbgRxBuf.Clear();")
				   << QStringLiteral("}");

		helperMethods.push_back(std::move(dbgHelpers));
	}

	for (const QStringList &hm : helperMethods)
	{
		QStringList block;
		block.reserve(hm.size());
		for (const QString &line : hm)
			block << (line.isEmpty() ? QString() : (memberIndent + line));
		methodBlocks.push_back(std::move(block));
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
		const QString csType = types.csharpTypeFor(v.typeId);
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

	if (!doc.eventDispatchers.empty())
	{
		if (hasClassMembers)
			out << QString();
		for (const Core::EventDispatcherDecl &d : doc.eventDispatchers)
		{
			QStringList typeArgs;
			for (const Core::FunctionParam &p : d.params)
				typeArgs << types.csharpTypeFor(p.typeId);
			const QString delegateType = typeArgs.isEmpty()
				? QStringLiteral("Action")
				: QStringLiteral("Action<%1>").arg(typeArgs.join(QStringLiteral(", ")));
			out << QStringLiteral("%1public event %2 %3;").arg(memberIndent, delegateType, d.name);
		}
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
