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
    "BackgroundColor": [34, 36, 40],
    "FineGridColor": [44, 47, 52],
    "CoarseGridColor": [24, 26, 29]
  }
}
)"));

	QtNodes::NodeStyle::setNodeStyle(QStringLiteral(R"(
{
  "NodeStyle": {
    "NormalBoundaryColor": [78, 84, 96],
    "SelectedBoundaryColor": [66, 150, 250],
    "GradientColor0": [54, 58, 66],
    "GradientColor1": [46, 50, 56],
    "GradientColor2": [41, 44, 50],
    "GradientColor3": [37, 40, 45],
    "ShadowColor": [15, 16, 18],
    "ShadowEnabled": true,
    "PaintedShadowEnabled": true,
    "FontColor": [235, 238, 244],
    "FontColorFaded": [140, 146, 158],
    "ConnectionPointColor": [170, 178, 192],
    "FilledConnectionPointColor": [74, 186, 255],
    "ErrorColor": [224, 72, 72],
    "WarningColor": [240, 178, 50],
    "ToolTipIconColor": [235, 238, 244],
    "PenWidth": 1.25,
    "HoveredPenWidth": 2.0,
    "ConnectionPointDiameter": 8.5,
    "Opacity": 0.94
  }
}
)"));

	QtNodes::ConnectionStyle::setConnectionStyle(QStringLiteral(R"(
{
  "ConnectionStyle": {
    "ConstructionColor": [150, 158, 172],
    "NormalColor": [82, 172, 235],
    "SelectedColor": [255, 190, 75],
    "SelectedHaloColor": [255, 152, 0],
    "HoveredColor": [148, 214, 255],
    "LineWidth": 2.6,
    "ConstructionLineWidth": 2.0,
    "PointDiameter": 9.5,
    "UseDataDefinedColors": true
  }
}
)"));
}

} // namespace LogicGraph
