#include "NodeRegistry.h"

#include "GraphStyles.h"
#include "nodes/CSharpScriptNode.h"
#include "nodes/ConstantNodes.h"
#include "nodes/ExtendedNodes.h"
#include "nodes/LogicNodes.h"
#include "nodes/MathNodes.h"
#include "nodes/ScriptFlowNodes.h"
#include "nodes/UnigineNodes.h"

namespace LogicGraph
{

namespace
{

template<typename ModelType>
void registerStyled(
	std::shared_ptr<QtNodes::NodeDelegateModelRegistry> &registry,
	const QString &category,
	NodeVisualCategory visualCategory)
{
	registry->registerModel<ModelType>(
		[visualCategory]() -> std::unique_ptr<QtNodes::NodeDelegateModel> {
			auto model = std::make_unique<ModelType>();
			applyCategoryNodeStyle(model.get(), visualCategory);
			return model;
		},
		category);
}

} // namespace

std::shared_ptr<QtNodes::NodeDelegateModelRegistry> createDefaultNodeRegistry()
{
	auto registry = std::make_shared<QtNodes::NodeDelegateModelRegistry>();

	// Constants / Inputs
	registerStyled<FloatConstantModel>(registry, QStringLiteral("Inputs"), NodeVisualCategory::Input);
	registerStyled<IntConstantModel>(registry, QStringLiteral("Inputs"), NodeVisualCategory::Input);
	registerStyled<BoolConstantModel>(registry, QStringLiteral("Inputs"), NodeVisualCategory::Input);
	registerStyled<StringConstantModel>(registry, QStringLiteral("Inputs"), NodeVisualCategory::Input);
	registerStyled<Vec3ConstantModel>(registry, QStringLiteral("Inputs"), NodeVisualCategory::Input);

	// Math
	registerStyled<AddNodeModel>(registry, QStringLiteral("Math"), NodeVisualCategory::Math);
	registerStyled<SubtractNodeModel>(registry, QStringLiteral("Math"), NodeVisualCategory::Math);
	registerStyled<MultiplyNodeModel>(registry, QStringLiteral("Math"), NodeVisualCategory::Math);
	registerStyled<DivideNodeModel>(registry, QStringLiteral("Math"), NodeVisualCategory::Math);
	registerStyled<ClampNodeModel>(registry, QStringLiteral("Math"), NodeVisualCategory::Math);
	registerStyled<LerpNodeModel>(registry, QStringLiteral("Math"), NodeVisualCategory::Math);
	registerStyled<RemapNodeModel>(registry, QStringLiteral("Math"), NodeVisualCategory::Math);
	registerStyled<MathFuncNodeModel>(registry, QStringLiteral("Math"), NodeVisualCategory::Math);
	registerStyled<MinMaxNodeModel>(registry, QStringLiteral("Math"), NodeVisualCategory::Math);
	registerStyled<RandomFloatNodeModel>(registry, QStringLiteral("Math"), NodeVisualCategory::Math);

	// Vector (Vec3)
	registerStyled<MakeVec3NodeModel>(registry, QStringLiteral("Vector"), NodeVisualCategory::Vector);
	registerStyled<BreakVec3NodeModel>(registry, QStringLiteral("Vector"), NodeVisualCategory::Vector);
	registerStyled<Vec3AddNodeModel>(registry, QStringLiteral("Vector"), NodeVisualCategory::Vector);
	registerStyled<Vec3SubtractNodeModel>(registry, QStringLiteral("Vector"), NodeVisualCategory::Vector);
	registerStyled<Vec3ScaleNodeModel>(registry, QStringLiteral("Vector"), NodeVisualCategory::Vector);
	registerStyled<Vec3LengthNormNodeModel>(registry, QStringLiteral("Vector"), NodeVisualCategory::Vector);
	registerStyled<Vec3DistanceNodeModel>(registry, QStringLiteral("Vector"), NodeVisualCategory::Vector);
	registerStyled<Vec3LerpNodeModel>(registry, QStringLiteral("Vector"), NodeVisualCategory::Vector);

	// Logic
	registerStyled<CompareFloatNodeModel>(registry, QStringLiteral("Logic"), NodeVisualCategory::Logic);
	registerStyled<LogicAndNodeModel>(registry, QStringLiteral("Logic"), NodeVisualCategory::Logic);
	registerStyled<LogicOrNodeModel>(registry, QStringLiteral("Logic"), NodeVisualCategory::Logic);
	registerStyled<LogicNotNodeModel>(registry, QStringLiteral("Logic"), NodeVisualCategory::Logic);
	registerStyled<SelectFloatNodeModel>(registry, QStringLiteral("Logic"), NodeVisualCategory::Logic);

	// String / Conversion
	registerStyled<FloatToStringNodeModel>(registry, QStringLiteral("String"), NodeVisualCategory::String);
	registerStyled<Vec3ToStringNodeModel>(registry, QStringLiteral("String"), NodeVisualCategory::String);
	registerStyled<StringConcatNodeModel>(registry, QStringLiteral("String"), NodeVisualCategory::String);

	// Blueprint / C# Execution Flow
	registerStyled<MethodEntryNodeModel>(registry, QStringLiteral("Flow / C#"), NodeVisualCategory::FlowEvent);
	registerStyled<IfBranchNodeModel>(registry, QStringLiteral("Flow / C#"), NodeVisualCategory::FlowControl);
	registerStyled<LoopNodeModel>(registry, QStringLiteral("Flow / C#"), NodeVisualCategory::FlowControl);
	registerStyled<StatementNodeModel>(registry, QStringLiteral("Flow / C#"), NodeVisualCategory::FlowControl);
	registerStyled<ReturnNodeModel>(registry, QStringLiteral("Flow / C#"), NodeVisualCategory::FlowEvent);
	registerStyled<ScriptVariableNodeModel>(registry, QStringLiteral("Flow / C#"), NodeVisualCategory::Input);

	// UNIGINE Editor Scene & Scripting
	registerStyled<CSharpScriptNodeModel>(registry, QStringLiteral("UNIGINE"), NodeVisualCategory::Unigine);
	registerStyled<LogToConsoleNodeModel>(registry, QStringLiteral("UNIGINE"), NodeVisualCategory::Unigine);
	registerStyled<SelectedNodeInfoModel>(registry, QStringLiteral("UNIGINE"), NodeVisualCategory::Unigine);
	registerStyled<FindNodeByNameModel>(registry, QStringLiteral("UNIGINE"), NodeVisualCategory::Unigine);
	registerStyled<SetNodePositionModel>(registry, QStringLiteral("UNIGINE"), NodeVisualCategory::Unigine);
	registerStyled<SetNodeScaleModel>(registry, QStringLiteral("UNIGINE"), NodeVisualCategory::Unigine);
	registerStyled<RotateNodeModel>(registry, QStringLiteral("UNIGINE"), NodeVisualCategory::Unigine);
	registerStyled<SetNodeEnabledModel>(registry, QStringLiteral("UNIGINE"), NodeVisualCategory::Unigine);

	// Debug / Outputs
	registerStyled<DisplayFloatNodeModel>(registry, QStringLiteral("Debug"), NodeVisualCategory::Debug);
	registerStyled<DisplayBoolNodeModel>(registry, QStringLiteral("Debug"), NodeVisualCategory::Debug);
	registerStyled<DisplayVec3NodeModel>(registry, QStringLiteral("Debug"), NodeVisualCategory::Debug);

	return registry;
}

} // namespace LogicGraph
