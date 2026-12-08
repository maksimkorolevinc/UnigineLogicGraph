#include "NodeRegistry.h"

#include "nodes/CSharpScriptNode.h"
#include "nodes/ConstantNodes.h"
#include "nodes/LogicNodes.h"
#include "nodes/MathNodes.h"
#include "nodes/ScriptFlowNodes.h"
#include "nodes/UnigineNodes.h"

namespace LogicGraph
{

std::shared_ptr<QtNodes::NodeDelegateModelRegistry> createDefaultNodeRegistry()
{
	auto registry = std::make_shared<QtNodes::NodeDelegateModelRegistry>();

	// Constants / Inputs
	registry->registerModel<FloatConstantModel>(QStringLiteral("Inputs"));
	registry->registerModel<IntConstantModel>(QStringLiteral("Inputs"));
	registry->registerModel<BoolConstantModel>(QStringLiteral("Inputs"));
	registry->registerModel<StringConstantModel>(QStringLiteral("Inputs"));
	registry->registerModel<Vec3ConstantModel>(QStringLiteral("Inputs"));

	// Math
	registry->registerModel<AddNodeModel>(QStringLiteral("Math"));
	registry->registerModel<SubtractNodeModel>(QStringLiteral("Math"));
	registry->registerModel<MultiplyNodeModel>(QStringLiteral("Math"));
	registry->registerModel<DivideNodeModel>(QStringLiteral("Math"));
	registry->registerModel<ClampNodeModel>(QStringLiteral("Math"));
	registry->registerModel<MakeVec3NodeModel>(QStringLiteral("Math"));
	registry->registerModel<BreakVec3NodeModel>(QStringLiteral("Math"));

	// Logic
	registry->registerModel<CompareFloatNodeModel>(QStringLiteral("Logic"));
	registry->registerModel<LogicAndNodeModel>(QStringLiteral("Logic"));
	registry->registerModel<LogicOrNodeModel>(QStringLiteral("Logic"));
	registry->registerModel<LogicNotNodeModel>(QStringLiteral("Logic"));
	registry->registerModel<SelectFloatNodeModel>(QStringLiteral("Logic"));

	// Debug / Outputs
	registry->registerModel<DisplayFloatNodeModel>(QStringLiteral("Debug"));
	registry->registerModel<DisplayBoolNodeModel>(QStringLiteral("Debug"));
	registry->registerModel<DisplayVec3NodeModel>(QStringLiteral("Debug"));
	registry->registerModel<LogToConsoleNodeModel>(QStringLiteral("UNIGINE"));

	// Blueprint / C# Execution Flow
	registry->registerModel<MethodEntryNodeModel>(QStringLiteral("Flow / C#"));
	registry->registerModel<IfBranchNodeModel>(QStringLiteral("Flow / C#"));
	registry->registerModel<LoopNodeModel>(QStringLiteral("Flow / C#"));
	registry->registerModel<StatementNodeModel>(QStringLiteral("Flow / C#"));
	registry->registerModel<ReturnNodeModel>(QStringLiteral("Flow / C#"));
	registry->registerModel<ScriptVariableNodeModel>(QStringLiteral("Flow / C#"));

	// UNIGINE Editor Scene & Scripting
	registry->registerModel<CSharpScriptNodeModel>(QStringLiteral("UNIGINE"));
	registry->registerModel<SelectedNodeInfoModel>(QStringLiteral("UNIGINE"));
	registry->registerModel<SetNodePositionModel>(QStringLiteral("UNIGINE"));

	return registry;
}

} // namespace LogicGraph
