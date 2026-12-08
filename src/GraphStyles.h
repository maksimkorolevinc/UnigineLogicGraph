#pragma once

#include <QString>

namespace QtNodes
{
class NodeDelegateModel;
}

namespace LogicGraph
{

enum class NodeVisualCategory
{
	Input,
	Math,
	Vector,
	Logic,
	String,
	FlowEvent,
	FlowControl,
	Unigine,
	Debug
};

void applyUnigineDarkGraphStyle();
void applyCategoryNodeStyle(QtNodes::NodeDelegateModel *model, NodeVisualCategory category);
QString logicGraphWindowStylesheet();

} // namespace LogicGraph
