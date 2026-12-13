#pragma once

#include "../core/BlueprintGraph.h"
#include "../core/NodeCatalog.h"
#include "../core/TypeSystem.h"

#include <QString>

#include <vector>

namespace LogicGraph::Codegen
{

enum class DiagnosticSeverity
{
	Info,
	Warning,
	Error
};

struct CompileDiagnostic
{
	DiagnosticSeverity severity = DiagnosticSeverity::Info;
	quint64 nodeId = 0;
	QString pinId;
	QString message;
	QString graphId;
};

struct CompileResult
{
	bool ok = false;
	QString fileName;
	QString generatedCode;
	std::vector<CompileDiagnostic> diagnostics;
};

struct CompileOptions
{
	bool enableDebugInstrumentation = false;
	quint16 debugPort = 47891;
};

class ICodegenBackend
{
public:
	virtual ~ICodegenBackend() = default;
	virtual QString id() const = 0;
	virtual CompileResult compile(
		const Core::BlueprintDocument &doc,
		const Core::TypeRegistry &types,
		const Core::NodeCatalog &catalog) const = 0;
};

} // namespace LogicGraph::Codegen
