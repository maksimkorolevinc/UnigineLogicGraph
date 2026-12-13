#include "GraphStyles.h"

#include <QtNodes/ConnectionStyle>
#include <QtNodes/GraphicsViewStyle>
#include <QtNodes/NodeStyle>

namespace LogicGraph
{

void applyUnigineDarkGraphStyle()
{
	QtNodes::GraphicsViewStyle::setStyle(QStringLiteral(R"(
{
  "GraphicsViewStyle": {
    "BackgroundColor": [38, 39, 41],
    "FineGridColor": [46, 47, 50],
    "CoarseGridColor": [56, 58, 61]
  }
}
)"));

	QtNodes::NodeStyle::setNodeStyle(QStringLiteral(R"(
{
  "NodeStyle": {
    "NormalBoundaryColor": [30, 31, 33],
    "SelectedBoundaryColor": [240, 155, 44],
    "GradientColor0": [56, 57, 60],
    "GradientColor1": [50, 51, 54],
    "GradientColor2": [46, 47, 50],
    "GradientColor3": [43, 44, 47],
    "ShadowColor": [10, 10, 12],
    "ShadowEnabled": true,
    "PaintedShadowEnabled": true,
    "FontColor": [232, 234, 237],
    "FontColorFaded": [150, 154, 160],
    "ConnectionPointColor": [176, 180, 186],
    "FilledConnectionPointColor": [120, 176, 204],
    "ErrorColor": [235, 86, 86],
    "WarningColor": [235, 178, 56],
    "ToolTipIconColor": [232, 234, 237],
    "PenWidth": 1.2,
    "HoveredPenWidth": 1.6,
    "ConnectionPointDiameter": 8.4,
    "Opacity": 0.97
  }
}
)"));

	QtNodes::ConnectionStyle::setConnectionStyle(QStringLiteral(R"(
{
  "ConnectionStyle": {
    "ConstructionColor": [170, 174, 180],
    "NormalColor": [120, 176, 204],
    "SelectedColor": [245, 170, 52],
    "SelectedHaloColor": [240, 155, 44],
    "HoveredColor": [178, 214, 232],
    "LineWidth": 2.2,
    "ConstructionLineWidth": 1.8,
    "PointDiameter": 8.4,
    "UseDataDefinedColors": true
  }
}
)"));
}

QString logicGraphWindowStylesheet()
{
	return QStringLiteral(R"(
QWidget#LogicGraphEditorWindow {
	background-color: #414245;
	color: #e4e4e4;
}
QToolBar#LogicGraphToolBar {
	background-color: #36373a;
	border: none;
	border-bottom: 1px solid #292a2b;
	spacing: 2px;
	padding: 2px 4px;
}
QToolBar#LogicGraphToolBar::separator {
	background-color: #515255;
	width: 1px;
	margin: 3px 4px;
}
QToolButton#LogicGraphCompileButton {
	background-color: #47809d;
	color: #f2f2f2;
	border: 1px solid #5592b2;
	border-radius: 2px;
	padding: 2px 9px;
	font-weight: 600;
}
QToolButton#LogicGraphCompileButton:hover {
	background-color: #5390af;
}
QToolButton#LogicGraphCompileButton:pressed {
	background-color: #3a6d87;
}
QToolButton#LogicGraphDebugButton:checked {
	background-color: #7b4426;
	color: #f7e6d4;
	border: 1px solid #b66434;
	border-radius: 2px;
	font-weight: 600;
}
QToolButton#LogicGraphContinueButton {
	background-color: #3a683e;
	color: #eef7ee;
	border: 1px solid #528f58;
	border-radius: 2px;
	padding: 2px 8px;
	font-weight: 600;
}
QToolButton#LogicGraphContinueButton:hover {
	background-color: #467d4b;
}
QToolButton#LogicGraphStepButton {
	background-color: #6f5728;
	color: #f9eed9;
	border: 1px solid #9b7a38;
	border-radius: 2px;
	padding: 2px 8px;
	font-weight: 600;
}
QToolButton#LogicGraphStepButton:hover {
	background-color: #846830;
}
QTabBar#LogicGraphTabs {
	background-color: #353639;
	border-bottom: 1px solid #292a2b;
}
QTabBar#LogicGraphTabs::tab {
	background-color: #353639;
	color: #b4b7bc;
	padding: 4px 12px;
	border: none;
	border-right: 1px solid #292a2b;
	border-bottom: 2px solid transparent;
	font-size: 11px;
}
QTabBar#LogicGraphTabs::tab:selected {
	background-color: #414245;
	color: #e4e4e4;
	font-weight: 600;
	border-bottom: 2px solid #47809d;
}
QTabBar#LogicGraphTabs::tab:hover:!selected {
	background-color: #3c3d40;
	color: #e4e4e4;
}
QFrame#LogicGraphStatusBar {
	background-color: #36373a;
	border-top: 1px solid #292a2b;
}
QWidget#LogicGraphEditorWindow QSplitter::handle {
	background-color: #292a2b;
}
QWidget#LogicGraphEditorWindow QSplitter::handle:hover {
	background-color: #47809d;
}
QLabel[lgRole="sectionHeader"] {
	background-color: #36373a;
	color: #e4e4e4;
	font-weight: 600;
	font-size: 11px;
	padding: 3px 6px;
	border-bottom: 1px solid #292a2b;
}
QLabel[lgRole="panelHeader"] {
	color: #e4e4e4;
	font-weight: 600;
	font-size: 11px;
}
QLabel[lgRole="muted"] {
	color: #9a9da3;
	font-size: 10px;
}
QLabel[lgRole="statusReady"] {
	color: #93D73B;
	font-size: 11px;
	font-weight: 600;
}
QLabel[lgRole="status"] {
	color: #c2c5cc;
	font-size: 11px;
}
QLabel[lgRole="zoom"] {
	color: #e4e4e4;
	font-size: 11px;
	font-weight: 600;
}
QToolButton[lgCompact="true"] {
	min-width: 0px;
	min-height: 0px;
	padding: 1px 4px;
}
QToolButton[lgIconBtn="true"] {
	min-width: 0px;
	min-height: 0px;
	padding: 0px;
}
QToolButton[lgMenuBtn="true"] {
	min-width: 0px;
	min-height: 0px;
	padding: 2px 18px 2px 8px;
}
QToolButton[lgMenuBtn="true"]::menu-indicator {
	subcontrol-origin: padding;
	subcontrol-position: right center;
	right: 5px;
	top: 1px;
	margin: 0px;
	padding: 0px;
}
)");
}

} // namespace LogicGraph
