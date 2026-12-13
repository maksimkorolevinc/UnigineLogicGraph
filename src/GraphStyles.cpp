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
    "BackgroundColor": [26, 28, 34],
    "FineGridColor": [36, 39, 46],
    "CoarseGridColor": [18, 20, 24]
  }
}
)"));

	QtNodes::NodeStyle::setNodeStyle(QStringLiteral(R"(
{
  "NodeStyle": {
    "NormalBoundaryColor": [74, 82, 96],
    "SelectedBoundaryColor": [78, 168, 255],
    "GradientColor0": [54, 59, 70],
    "GradientColor1": [44, 48, 56],
    "GradientColor2": [37, 40, 47],
    "GradientColor3": [33, 36, 42],
    "ShadowColor": [12, 13, 16],
    "ShadowEnabled": true,
    "PaintedShadowEnabled": true,
    "FontColor": [238, 241, 246],
    "FontColorFaded": [142, 150, 164],
    "ConnectionPointColor": [172, 182, 198],
    "FilledConnectionPointColor": [82, 196, 255],
    "ErrorColor": [232, 76, 76],
    "WarningColor": [242, 184, 58],
    "ToolTipIconColor": [238, 241, 246],
    "PenWidth": 1.35,
    "HoveredPenWidth": 2.1,
    "ConnectionPointDiameter": 8.8,
    "Opacity": 0.95
  }
}
)"));

	QtNodes::ConnectionStyle::setConnectionStyle(QStringLiteral(R"(
{
  "ConnectionStyle": {
    "ConstructionColor": [160, 168, 182],
    "NormalColor": [88, 182, 245],
    "SelectedColor": [255, 196, 76],
    "SelectedHaloColor": [255, 152, 0],
    "HoveredColor": [162, 224, 255],
    "LineWidth": 2.6,
    "ConstructionLineWidth": 2.0,
    "PointDiameter": 9.0,
    "UseDataDefinedColors": true
  }
}
)"));
}

QString logicGraphWindowStylesheet()
{
	return QStringLiteral(R"(
QWidget#LogicGraphEditorWindow {
	background-color: #1f2228;
	color: #dce2ec;
}
QToolBar {
	background-color: #262a32;
	border: none;
	border-bottom: 1px solid #16181d;
	spacing: 4px;
	padding: 4px 6px;
}
QToolBar::separator {
	background-color: #3a404c;
	width: 1px;
	margin: 4px 6px;
}
QToolButton {
	background-color: #2f343e;
	color: #dce2ec;
	border: 1px solid #3c4350;
	border-radius: 4px;
	padding: 4px 9px;
	font-size: 11px;
	font-weight: 500;
}
QToolButton:hover {
	background-color: #3a4150;
	border-color: #5492d6;
	color: #ffffff;
}
QToolButton:pressed {
	background-color: #252932;
}
QToolButton:checked {
	background-color: #2d5584;
	border-color: #4d90df;
	color: #ffffff;
}
QSplitter::handle {
	background-color: #16181d;
}
QSplitter::handle:hover {
	background-color: #4d90df;
}
QTabWidget::pane {
	border: none;
	background-color: #22262d;
}
QTabBar::tab {
	background-color: #1c1f25;
	color: #9ba4b4;
	padding: 6px 12px;
	border: none;
	border-bottom: 2px solid transparent;
	font-size: 11px;
	font-weight: 600;
}
QTabBar::tab:selected {
	background-color: #22262d;
	color: #eef2f8;
	border-bottom: 2px solid #4d90df;
}
QTabBar::tab:hover:!selected {
	color: #d0d7e3;
}
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
	background-color: #191c21;
	color: #e4e9f2;
	border: 1px solid #353b47;
	border-radius: 4px;
	padding: 3px 6px;
	font-size: 11px;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {
	border-color: #4d90df;
}
QScrollArea {
	background-color: #22262d;
	border: none;
}
QScrollArea > QWidget > QWidget {
	background-color: #22262d;
}
QTreeWidget, QListWidget {
	background-color: #1e2127;
	color: #d6dce6;
	border: 1px solid #2d323c;
	border-radius: 4px;
	outline: none;
	font-size: 11px;
}
QTreeWidget::item, QListWidget::item {
	padding: 3px 4px;
	border-radius: 3px;
}
QTreeWidget::item:hover, QListWidget::item:hover {
	background-color: #2c3340;
}
QTreeWidget::item:selected, QListWidget::item:selected {
	background-color: #2d5584;
	color: #ffffff;
}
QPushButton {
	background-color: #2f3540;
	color: #dce2ec;
	border: 1px solid #3e4554;
	border-radius: 4px;
	padding: 3px 8px;
	font-size: 11px;
}
QPushButton:hover {
	background-color: #3c4454;
	border-color: #5492d6;
}
QPushButton:pressed {
	background-color: #242831;
}
QCheckBox {
	color: #dce2ec;
	font-size: 11px;
}
QFrame#LogicGraphStatusBar {
	background-color: #23272f;
	border-top: 1px solid #15171c;
}
)");
}

} // namespace LogicGraph
