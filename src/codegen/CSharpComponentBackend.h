#pragma once

#include "ICodegenBackend.h"

#include <QString>

#include <functional>
#include <unordered_map>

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
	virtual void closeBlock() = 0;

	virtual void emitFromExecPin(quint64 nodeId, const QString &outExecPinId, quint64 stopAtNodeId = 0) = 0;
	virtual void emitSubChain(quint64 startNodeId, const QString &startInPinId, quint64 stopAtNodeId = 0) = 0;
	virtual std::pair<quint64, QString> nextExecTarget(quint64 nodeId, const QString &outExecPinId) const = 0;
	virtual quint64 findMergeNode(quint64 nodeA, quint64 nodeB) const = 0;

	virtual void requireField(const QString &fieldKey, const QString &declarationLine) = 0;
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

	const CSharpNodeEmitterRegistry &emitters() const { return m_emitters; }
	CSharpNodeEmitterRegistry &emitters() { return m_emitters; }

private:
	CSharpNodeEmitterRegistry m_emitters;
};

} // namespace LogicGraph::Codegen
