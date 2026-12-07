#pragma once

#include <QtNodes/NodeDelegateModelRegistry>

#include <memory>

namespace LogicGraph
{

std::shared_ptr<QtNodes::NodeDelegateModelRegistry> createDefaultNodeRegistry();

} // namespace LogicGraph
