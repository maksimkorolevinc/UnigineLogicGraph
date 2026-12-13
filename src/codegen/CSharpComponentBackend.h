#pragma once

#include "ICodegenBackend.h"

#include <QString>
#include <QStringList>

#include <functional>
#include <unordered_map>
#include <vector>

namespace LogicGraph::Codegen
{

class CSharpEmitContext
{
public:
	virtual ~CSharpEmitContext() = default;

	virtual const Core::BlueprintDocument &document() const = 0;
	virtual const Core::FunctionGraph &graph() const = 0;
	virtual const Core::TypeRegistry &types() const = 0;
	virtual const Core::NodeCatalog &catalog() const = 0;

	virtual QString resolveInput(quint64 nodeId, const QString &pinId) = 0;
	virtual void setScopedOutput(quint64 nodeId, const QString &pinId, const QString &expr) = 0;
	virtual void clearScopedOutput(quint64 nodeId, const QString &pinId) = 0;

	virtual void addLine(const QString &line) = 0;
	virtual void openBlock(const QString &header = {}) = 0;
	virtual void closeBlock(const QString &suffix = {}) = 0;

	virtual void emitFromExecPin(quint64 nodeId, const QString &outExecPinId, quint64 stopAtNodeId = 0) = 0;
	virtual void emitSubChain(
		quint64 startNodeId,
		const QString &startInPinId,
		quint64 stopAtNodeId = 0,
		quint64 fromNodeId = 0,
		const QString &fromOutPinId = {}) = 0;
	virtual std::pair<quint64, QString> nextExecTarget(quint64 nodeId, const QString &outExecPinId) const = 0;
	virtual quint64 findMergeNode(quint64 nodeA, quint64 nodeB) const = 0;
	virtual quint64 findMultiMergeNode(const std::vector<quint64> &branchStarts) const = 0;
	virtual bool lastLineIsTerminator() const = 0;

	virtual void requireField(const QString &fieldKey, const QString &declarationLine) = 0;
	virtual void requireUsing(const QString &usingNamespace) = 0;
	virtual void requireHelperMethod(const QString &helperKey, const QStringList &methodLines) = 0;
	virtual void requireTimerTickBlock(const QString &tickKey, const QStringList &blockLines) = 0;
	virtual void requireShutdownBlock(const QString &shutdownKey, const QStringList &blockLines) = 0;
	virtual void enterCallbackScope() = 0;
	virtual void leaveCallbackScope() = 0;
	virtual bool inCallbackScope() const = 0;
	virtual void enterLoopScope(quint64 loopNodeId) = 0;
	virtual void leaveLoopScope(quint64 loopNodeId) = 0;
	virtual bool isInsideLoop(quint64 loopNodeId) const = 0;
	virtual bool isInnermostLoop(quint64 loopNodeId) const = 0;
	virtual void addDiagnostic(DiagnosticSeverity severity, quint64 nodeId, const QString &message, const QString &pinId = {}) = 0;
};

using CSharpExecEmitterFn = std::function<bool(
	CSharpEmitContext &ctx,
	const Core::NodeInstance &node,
	const Core::NodeDescriptor &desc,
	const QString &enteredPinId,
	quint64 stopAtNodeId,
	bool &outContinueLinear)>;

using CSharpPureEmitterFn = std::function<QString(
	CSharpEmitContext &ctx,
	const Core::NodeInstance &node,
	const Core::NodeDescriptor &desc,
	const QString &outPinId)>;

class CSharpNodeEmitterRegistry
{
public:
	void registerExecEmitter(const QString &descriptorId, CSharpExecEmitterFn fn);
	void registerPureEmitter(const QString &descriptorId, CSharpPureEmitterFn fn);

	const CSharpExecEmitterFn *findExecEmitter(const QString &descriptorId) const;
	const CSharpPureEmitterFn *findPureEmitter(const QString &descriptorId) const;

	static CSharpNodeEmitterRegistry createDefault();

private:
	std::unordered_map<QString, CSharpExecEmitterFn> m_execEmitters;
	std::unordered_map<QString, CSharpPureEmitterFn> m_pureEmitters;
};

void registerDefaultCSharpEmitters(CSharpNodeEmitterRegistry &registry);

class CSharpComponentBackend final : public ICodegenBackend
{
public:
	explicit CSharpComponentBackend(CSharpNodeEmitterRegistry emitters = CSharpNodeEmitterRegistry::createDefault());

	QString id() const override { return QStringLiteral("unigine_csharp_component"); }

	CompileResult compile(
		const Core::BlueprintDocument &doc,
		const Core::TypeRegistry &types,
		const Core::NodeCatalog &catalog) const override;

	CompileResult compile(
		const Core::BlueprintDocument &doc,
		const Core::TypeRegistry &types,
		const Core::NodeCatalog &catalog,
		const CompileOptions &options) const;

	const CSharpNodeEmitterRegistry &emitters() const { return m_emitters; }
	CSharpNodeEmitterRegistry &emitters() { return m_emitters; }

private:
	CSharpNodeEmitterRegistry m_emitters;
};

} // namespace LogicGraph::Codegen
