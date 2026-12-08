#pragma once

#include <QtNodes/DataFlowGraphModel>

#include <QPointF>
#include <QString>

namespace LogicGraph
{

struct CSharpConversionResult
{
	bool ok = false;
	QString className;
	int nodesCreated = 0;
	int connectionsCreated = 0;
	int methodsConverted = 0;
	QString error;
};

CSharpConversionResult importCSharpFileToGraph(
	const QString &filePath,
	QtNodes::DataFlowGraphModel &model,
	const QPointF &origin = QPointF(0.0, 0.0));

QString exportGraphToCSharp(
	QtNodes::DataFlowGraphModel &model,
	const QString &className = QStringLiteral("GeneratedLogicComponent"));

} // namespace LogicGraph
