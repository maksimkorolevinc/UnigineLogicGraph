#include "DetailsPanel.h"
#include "BlueprintGraphModel.h"
#include "UnigineBridge.h"

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPaintEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStyle>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace LogicGraph::Editor
{

namespace
{

class ColorSwatchButton final : public QAbstractButton
{
public:
	explicit ColorSwatchButton(const QColor &color, QWidget *parent = nullptr)
		: QAbstractButton(parent)
		, m_color(color)
	{
		setFixedSize(16, 16);
		setCheckable(true);
		setCursor(Qt::PointingHandCursor);
	}

	QSize sizeHint() const override { return {16, 16}; }
	QSize minimumSizeHint() const override { return {16, 16}; }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, false);

		const QRect r = rect().adjusted(0, 0, -1, -1);
		p.fillRect(r, m_color);

		if (isChecked())
		{
			p.setPen(QPen(QColor(228, 228, 228), 1.0));
			p.drawRect(r);
			p.setPen(QPen(QColor(32, 33, 34), 1.0));
			p.drawRect(r.adjusted(1, 1, -1, -1));
		}
		else if (underMouse())
		{
			p.setPen(QPen(QColor(190, 194, 200), 1.0));
			p.drawRect(r);
		}
		else
		{
			p.setPen(QPen(QColor(32, 33, 34), 1.0));
			p.drawRect(r);
		}
	}

private:
	QColor m_color;
};

QLabel *makeSectionHeader(const QString &text, QWidget *parent)
{
	auto *lbl = new QLabel(text, parent);
	lbl->setProperty("lgRole", QStringLiteral("sectionHeader"));
	lbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	return lbl;
}

void configureCompactCombo(QComboBox *combo)
{
	if (!combo)
		return;
	combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	combo->setMinimumContentsLength(6);
	combo->setMinimumWidth(0);
	combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void configureCompactForm(QFormLayout *form)
{
	if (!form)
		return;
	form->setContentsMargins(0, 0, 0, 0);
	form->setHorizontalSpacing(8);
	form->setVerticalSpacing(5);
	form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
}

QToolButton *makeIconToolButton(const QString &text, const QString &tooltip, int size, QWidget *parent)
{
	auto *btn = new QToolButton(parent);
	btn->setText(text);
	btn->setToolTip(tooltip);
	btn->setAutoRaise(true);
	btn->setProperty("lgIconBtn", true);
	btn->setFixedSize(size, size);
	return btn;
}

class ElidedLabel final : public QLabel
{
public:
	explicit ElidedLabel(QWidget *parent = nullptr)
		: QLabel(parent)
	{
		setMinimumWidth(0);
		setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	}

	QSize sizeHint() const override
	{
		const QSize s = QLabel::sizeHint();
		return {s.width(), std::max(s.height(), 20)};
	}

	QSize minimumSizeHint() const override
	{
		return {0, sizeHint().height()};
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		const QRect r = contentsRect();
		const QString elided = fontMetrics().elidedText(text(), Qt::ElideRight, r.width());
		style()->drawItemText(&p, r, static_cast<int>(alignment()), palette(), isEnabled(), elided, foregroundRole());
	}
};

bool supportsValueEditor(const Core::TypeRegistry &types, const QString &typeId)
{
	if (typeId == QStringLiteral("core.bool") ||
		typeId == QStringLiteral("core.int") ||
		typeId == QStringLiteral("core.float") ||
		typeId == QStringLiteral("core.double") ||
		typeId == QStringLiteral("core.string") ||
		typeId == QStringLiteral("unigine.node") ||
		typeId == QStringLiteral("unigine.vec2") ||
		typeId == QStringLiteral("unigine.vec3") ||
		typeId == QStringLiteral("unigine.vec4") ||
		typeId == QStringLiteral("unigine.fvec2") ||
		typeId == QStringLiteral("unigine.fvec3") ||
		typeId == QStringLiteral("unigine.fvec4") ||
		typeId == QStringLiteral("unigine.ivec2") ||
		typeId == QStringLiteral("unigine.ivec3") ||
		typeId == QStringLiteral("unigine.quat"))
	{
		return true;
	}
	const Core::TypeDescriptor *td = types.findType(typeId);
	return td && td->valueEditorKind == QStringLiteral("enum");
}

QJsonValue defaultJsonValueForElement(const Core::TypeRegistry &types, const QString &typeId)
{
	if (typeId == QStringLiteral("core.bool"))
		return false;
	if (typeId == QStringLiteral("core.int"))
		return 0;
	if (typeId == QStringLiteral("core.float") || typeId == QStringLiteral("core.double"))
		return 0.0;
	if (typeId == QStringLiteral("core.string"))
		return QString();
	if (typeId == QStringLiteral("unigine.node"))
		return QJsonValue();
	if (typeId == QStringLiteral("unigine.vec2") || typeId == QStringLiteral("unigine.fvec2") || typeId == QStringLiteral("unigine.ivec2"))
		return QJsonArray{0.0, 0.0};
	if (typeId == QStringLiteral("unigine.vec3") || typeId == QStringLiteral("unigine.fvec3") || typeId == QStringLiteral("unigine.ivec3"))
		return QJsonArray{0.0, 0.0, 0.0};
	if (typeId == QStringLiteral("unigine.vec4") || typeId == QStringLiteral("unigine.fvec4"))
		return QJsonArray{0.0, 0.0, 0.0, 0.0};
	if (typeId == QStringLiteral("unigine.quat"))
		return QJsonArray{0.0, 0.0, 0.0, 1.0};
	const Core::TypeDescriptor *td = types.findType(typeId);
	if (td && td->valueEditorKind == QStringLiteral("enum") && !td->enumValues.isEmpty())
		return td->enumValues.first();
	return QJsonValue();
}

} // namespace

DetailsPanel::DetailsPanel(BlueprintGraphModel *model, QWidget *parent)
	: QWidget(parent)
	, m_model(model)
{
	setMinimumWidth(220);
	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);

	m_scroll = new QScrollArea(this);
	m_scroll->setWidgetResizable(true);
	m_scroll->setFrameShape(QFrame::NoFrame);
	m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	root->addWidget(m_scroll);

	if (m_model)
	{
		connect(m_model, &BlueprintGraphModel::variablesChanged, this, &DetailsPanel::refresh);
		connect(m_model, &BlueprintGraphModel::eventDispatchersChanged, this, &DetailsPanel::refresh);
		connect(m_model, &BlueprintGraphModel::graphsChanged, this, &DetailsPanel::refresh);
		connect(m_model, &BlueprintGraphModel::commentsChanged, this, &DetailsPanel::refresh);
		connect(m_model, &BlueprintGraphModel::commentBoxUpdated, this, [this](quint64 id) {
			if (m_mode == Mode::CommentBox && m_commentId == id)
				refresh();
		});
		connect(m_model, &BlueprintGraphModel::documentMetaChanged, this, &DetailsPanel::refresh);
		connect(m_model, &QtNodes::AbstractGraphModel::nodeDeleted, this, [this](QtNodes::NodeId id) {
			if (m_mode == Mode::Node && m_nodeId == id)
				inspectClassSettings();
		});
		connect(m_model, &QtNodes::AbstractGraphModel::connectionCreated, this, [this](QtNodes::ConnectionId const &cid) {
			if (m_mode == Mode::Node && (m_nodeId == cid.inNodeId || m_nodeId == cid.outNodeId))
				refresh();
		});
		connect(m_model, &QtNodes::AbstractGraphModel::connectionDeleted, this, [this](QtNodes::ConnectionId const &cid) {
			if (m_mode == Mode::Node && (m_nodeId == cid.inNodeId || m_nodeId == cid.outNodeId))
				refresh();
		});
		connect(m_model, &QtNodes::AbstractGraphModel::modelReset, this, [this]() {
			if (!m_model || m_updatingFromUi)
				return;
			if (m_mode == Mode::Node && m_model->nodeExists(m_nodeId))
			{
				rebuildUi();
				return;
			}
			if (m_mode == Mode::Variable && m_model->document().findVariable(m_variableId) != nullptr)
			{
				rebuildUi();
				return;
			}
			if (m_mode == Mode::Function && m_model->document().findGraph(m_functionGraphId) != nullptr)
			{
				rebuildUi();
				return;
			}
			if (m_mode == Mode::EventDispatcher && m_model->document().findEventDispatcher(m_dispatcherId) != nullptr)
			{
				rebuildUi();
				return;
			}
			if (m_mode == Mode::CommentBox && m_model->findCommentBox(m_commentId) != nullptr)
			{
				rebuildUi();
				return;
			}
			if (!m_model->activeGraph().isEventGraph)
				inspectFunction(m_model->activeGraphId());
			else
				inspectClassSettings();
		});
	}

	rebuildUi();
}

QSize DetailsPanel::sizeHint() const
{
	return {260, 400};
}

QSize DetailsPanel::minimumSizeHint() const
{
	return {220, 120};
}

void DetailsPanel::inspectNode(QtNodes::NodeId nodeId)
{
	if (m_model && m_model->nodeExists(nodeId))
	{
		m_mode = Mode::Node;
		m_nodeId = nodeId;
		m_variableId.clear();
		m_functionGraphId.clear();
		m_dispatcherId.clear();
		rebuildUi();
	}
	else
	{
		inspectClassSettings();
	}
}

void DetailsPanel::inspectVariable(const QString &variableId)
{
	if (m_model && m_model->document().findVariable(variableId) != nullptr)
	{
		m_mode = Mode::Variable;
		m_variableId = variableId;
		m_nodeId = QtNodes::InvalidNodeId;
		m_functionGraphId.clear();
		m_dispatcherId.clear();
		rebuildUi();
	}
	else
	{
		inspectClassSettings();
	}
}

void DetailsPanel::inspectFunction(const QString &graphId)
{
	const Core::FunctionGraph *fg = m_model ? m_model->document().findGraph(graphId) : nullptr;
	if (fg && !fg->isEventGraph)
	{
		m_mode = Mode::Function;
		m_functionGraphId = fg->id;
		m_nodeId = QtNodes::InvalidNodeId;
		m_variableId.clear();
		m_dispatcherId.clear();
		m_commentId = 0;
		rebuildUi();
	}
	else
	{
		inspectClassSettings();
	}
}

void DetailsPanel::inspectEventDispatcher(const QString &dispatcherId)
{
	const Core::EventDispatcherDecl *disp = m_model ? m_model->document().findEventDispatcher(dispatcherId) : nullptr;
	if (disp)
	{
		m_mode = Mode::EventDispatcher;
		m_dispatcherId = disp->id;
		m_nodeId = QtNodes::InvalidNodeId;
		m_variableId.clear();
		m_functionGraphId.clear();
		m_commentId = 0;
		rebuildUi();
	}
	else
	{
		inspectClassSettings();
	}
}

void DetailsPanel::inspectCommentBox(quint64 commentId)
{
	if (m_model && m_model->findCommentBox(commentId) != nullptr)
	{
		m_mode = Mode::CommentBox;
		m_commentId = commentId;
		m_nodeId = QtNodes::InvalidNodeId;
		m_variableId.clear();
		m_functionGraphId.clear();
		m_dispatcherId.clear();
		rebuildUi();
	}
	else
	{
		inspectClassSettings();
	}
}

void DetailsPanel::inspectClassSettings()
{
	m_mode = Mode::ClassSettings;
	m_nodeId = QtNodes::InvalidNodeId;
	m_variableId.clear();
	m_functionGraphId.clear();
	m_dispatcherId.clear();
	m_commentId = 0;
	rebuildUi();
}

void DetailsPanel::refresh()
{
	if (!m_model || m_updatingFromUi)
		return;
	rebuildUi();
}

void DetailsPanel::detachModel()
{
	if (m_model)
	{
		disconnect(m_model, nullptr, this, nullptr);
		m_model = nullptr;
	}
}

QWidget *DetailsPanel::createValueEditor(
	const QString &typeId,
	const QJsonValue &initialValue,
	std::function<void(const QJsonValue &)> onChanged)
{
	if (!m_model)
		return nullptr;

	if (typeId == QStringLiteral("core.bool"))
	{
		auto *cb = new QCheckBox();
		cb->setChecked(initialValue.toBool(false));
		connect(cb, &QCheckBox::toggled, this, [this, onChanged](bool checked) {
			if (!m_model)
				return;
			m_updatingFromUi = true;
			onChanged(checked);
			m_updatingFromUi = false;
		});
		return cb;
	}

	if (typeId == QStringLiteral("core.int"))
	{
		auto *sb = new QSpinBox();
		sb->setRange(-10000000, 10000000);
		sb->setKeyboardTracking(false);
		sb->setMinimumWidth(0);
		sb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		sb->setValue(initialValue.toInt(0));
		connect(sb, qOverload<int>(&QSpinBox::valueChanged), this, [this, onChanged](int v) {
			if (!m_model)
				return;
			m_updatingFromUi = true;
			onChanged(v);
			m_updatingFromUi = false;
		});
		return sb;
	}

	if (typeId == QStringLiteral("core.float") || typeId == QStringLiteral("core.double"))
	{
		auto *dsb = new QDoubleSpinBox();
		dsb->setRange(-1e7, 1e7);
		dsb->setDecimals(4);
		dsb->setSingleStep(0.1);
		dsb->setKeyboardTracking(false);
		dsb->setMinimumWidth(0);
		dsb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		dsb->setValue(initialValue.toDouble(0.0));
		connect(dsb, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, onChanged](double v) {
			if (!m_model)
				return;
			m_updatingFromUi = true;
			onChanged(v);
			m_updatingFromUi = false;
		});
		return dsb;
	}

	if (typeId == QStringLiteral("core.string"))
	{
		auto *le = new QLineEdit(initialValue.toString());
		le->setMinimumWidth(0);
		le->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		connect(le, &QLineEdit::editingFinished, this, [this, le, onChanged]() {
			if (!m_model)
				return;
			m_updatingFromUi = true;
			onChanged(le->text());
			m_updatingFromUi = false;
		});
		return le;
	}

	if (typeId == QStringLiteral("unigine.node"))
	{
		auto *cb = new QCheckBox(QStringLiteral("Self (this.node)"));
		cb->setChecked(initialValue.toString() == QStringLiteral("__self_node"));
		connect(cb, &QCheckBox::toggled, this, [this, onChanged](bool checked) {
			if (!m_model)
				return;
			m_updatingFromUi = true;
			onChanged(checked ? QJsonValue(QStringLiteral("__self_node")) : QJsonValue());
			m_updatingFromUi = false;
		});
		return cb;
	}

	int vecCompCount = 0;
	if (typeId == QStringLiteral("unigine.vec2") || typeId == QStringLiteral("unigine.fvec2") || typeId == QStringLiteral("unigine.ivec2"))
		vecCompCount = 2;
	else if (typeId == QStringLiteral("unigine.vec3") || typeId == QStringLiteral("unigine.fvec3") || typeId == QStringLiteral("unigine.ivec3"))
		vecCompCount = 3;
	else if (typeId == QStringLiteral("unigine.vec4") || typeId == QStringLiteral("unigine.fvec4") || typeId == QStringLiteral("unigine.quat"))
		vecCompCount = 4;

	if (vecCompCount > 0)
	{
		auto *container = new QWidget();
		container->setMinimumWidth(0);
		container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		auto *row = new QHBoxLayout(container);
		row->setContentsMargins(0, 0, 0, 0);
		row->setSpacing(3);

		const QJsonArray initArr = initialValue.toArray();
		auto boxes = std::make_shared<std::array<QDoubleSpinBox *, 4>>();
		boxes->fill(nullptr);

		for (int i = 0; i < vecCompCount; ++i)
		{
			auto *dsb = new QDoubleSpinBox(container);
			dsb->setRange(-1e6, 1e6);
			dsb->setDecimals(typeId.contains(QStringLiteral("ivec")) ? 0 : 2);
			dsb->setSingleStep(0.1);
			dsb->setKeyboardTracking(false);
			dsb->setButtonSymbols(QAbstractSpinBox::NoButtons);
			dsb->setMinimumWidth(34);
			dsb->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			dsb->setValue(i < initArr.size() ? initArr[i].toDouble(0.0) : 0.0);
			(*boxes)[static_cast<size_t>(i)] = dsb;
			row->addWidget(dsb, 1);
		}

		auto emitVec = [this, boxes, vecCompCount, onChanged]() {
			if (!m_model)
				return;
			QJsonArray arr;
			for (int i = 0; i < vecCompCount; ++i)
				arr.append((*boxes)[static_cast<size_t>(i)]->value());
			m_updatingFromUi = true;
			onChanged(arr);
			m_updatingFromUi = false;
		};

		for (int i = 0; i < vecCompCount; ++i)
		{
			connect((*boxes)[static_cast<size_t>(i)], qOverload<double>(&QDoubleSpinBox::valueChanged), this, emitVec);
		}
		return container;
	}

	const Core::TypeDescriptor *td = m_model ? m_model->types().findType(typeId) : nullptr;
	if (td && td->valueEditorKind == QStringLiteral("enum"))
	{
		if (!td->enumValues.isEmpty())
		{
			auto *combo = new QComboBox();
			combo->setEditable(true);
			configureCompactCombo(combo);
			combo->addItems(td->enumValues);
			QString cur = initialValue.toString();
			if (cur.isEmpty())
				cur = td->enumValues.first();
			combo->setCurrentText(cur);
			connect(combo, &QComboBox::currentTextChanged, this, [this, onChanged](const QString &txt) {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				onChanged(txt.trimmed());
				m_updatingFromUi = false;
			});
			return combo;
		}
		auto *le = new QLineEdit(initialValue.toString());
		le->setMinimumWidth(0);
		le->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		le->setPlaceholderText(QStringLiteral("Enum member..."));
		connect(le, &QLineEdit::editingFinished, this, [this, le, onChanged]() {
			if (!m_model)
				return;
			m_updatingFromUi = true;
			onChanged(le->text().trimmed());
			m_updatingFromUi = false;
		});
		return le;
	}

	return nullptr;
}

void DetailsPanel::rebuildUi()
{
	auto *content = new QWidget();
	content->setMinimumWidth(0);
	content->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	auto *root = new QVBoxLayout(content);
	root->setContentsMargins(6, 6, 6, 6);
	root->setSpacing(6);

	if (!m_model)
	{
		m_scroll->setWidget(content);
		return;
	}

	if (m_mode == Mode::ClassSettings)
	{
		root->addWidget(makeSectionHeader(QStringLiteral("Class Settings"), content));
		auto *form = new QFormLayout();
		configureCompactForm(form);

		auto *classEdit = new QLineEdit(m_model->document().className, content);
		classEdit->setMinimumWidth(0);
		auto *nsEdit = new QLineEdit(m_model->document().namespaceName, content);
		nsEdit->setMinimumWidth(0);
		auto *baseEdit = new QLineEdit(m_model->document().baseClass, content);
		baseEdit->setMinimumWidth(0);

		auto *outRow = new QWidget(content);
		outRow->setMinimumWidth(0);
		outRow->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		auto *outLayout = new QHBoxLayout(outRow);
		outLayout->setContentsMargins(0, 0, 0, 0);
		outLayout->setSpacing(3);

		auto *outDirEdit = new QLineEdit(m_model->document().outputDirectory, outRow);
		outDirEdit->setMinimumWidth(0);
		outDirEdit->setPlaceholderText(QStringLiteral("Auto (next to .ugraph)"));
		auto *browseOutBtn = makeIconToolButton(
			QStringLiteral("..."),
			QStringLiteral("Choose C# output folder inside project data/"),
			22,
			outRow);
		outLayout->addWidget(outDirEdit, 1);
		outLayout->addWidget(browseOutBtn);

		auto applyClass = [this, classEdit, nsEdit, baseEdit, outDirEdit]() {
			if (!m_model)
				return;
			m_updatingFromUi = true;
			m_model->setClassSettings(classEdit->text(), nsEdit->text(), baseEdit->text(), outDirEdit->text());
			m_updatingFromUi = false;
		};
		connect(classEdit, &QLineEdit::editingFinished, this, applyClass);
		connect(nsEdit, &QLineEdit::editingFinished, this, applyClass);
		connect(baseEdit, &QLineEdit::editingFinished, this, applyClass);
		connect(outDirEdit, &QLineEdit::editingFinished, this, applyClass);
		connect(browseOutBtn, &QToolButton::clicked, this, [this, outDirEdit, applyClass]() {
			const QString dataRoot = UnigineBridge::resolvedProjectDataDir();
			QString startDir = dataRoot;
			if (!outDirEdit->text().trimmed().isEmpty())
			{
				const QString candidate = QDir(dataRoot).filePath(outDirEdit->text().trimmed());
				if (QDir(candidate).exists())
					startDir = candidate;
			}
			const QString chosen = QFileDialog::getExistingDirectory(
				this,
				QStringLiteral("Select C# Output Folder (inside data/)"),
				startDir);
			if (chosen.isEmpty())
				return;
			QString rel = UnigineBridge::toVirtualAssetPath(chosen);
			if (rel.isEmpty() && QDir::cleanPath(chosen).compare(QDir::cleanPath(dataRoot), Qt::CaseInsensitive) == 0)
				rel = QString();
			outDirEdit->setText(rel.isEmpty() ? QDir::cleanPath(chosen) : rel);
			applyClass();
		});

		auto *statusLbl = new ElidedLabel(content);
		const Unigine::PropertyPtr compiledProp = UnigineBridge::findCompiledComponentProperty(
			m_model->document().className,
			QString(),
			m_model->document().propertyGuid);
		if (compiledProp)
		{
			const QString propName = QString::fromUtf8(compiledProp->getName() ? compiledProp->getName() : "");
			const QString propGuid = QString::fromUtf8(compiledProp->getGUID().makeString().get());
			const QString resolvedPropName = propName.isEmpty() ? m_model->document().className : propName;
			if (resolvedPropName.compare(m_model->document().className.trimmed(), Qt::CaseInsensitive) == 0)
				statusLbl->setText(QStringLiteral("Compiled (Ready)"));
			else
				statusLbl->setText(QStringLiteral("Ready (%1)").arg(resolvedPropName));
			statusLbl->setToolTip(QStringLiteral("Component: %1\nUNIGINE Property GUID: %2").arg(resolvedPropName, propGuid));
			statusLbl->setProperty("lgRole", QStringLiteral("statusReady"));
		}
		else
		{
			statusLbl->setText(QStringLiteral("Not compiled (F7)"));
			statusLbl->setToolTip(QStringLiteral("Press F7 or click Compile to generate the C# component"));
			statusLbl->setProperty("lgRole", QStringLiteral("muted"));
		}

		form->addRow(QStringLiteral("Class Name"), classEdit);
		form->addRow(QStringLiteral("Namespace"), nsEdit);
		form->addRow(QStringLiteral("Base Class"), baseEdit);
		form->addRow(QStringLiteral("Output Folder"), outRow);
		form->addRow(QStringLiteral("Component"), statusLbl);
		root->addLayout(form);

		auto *actionsRow = new QHBoxLayout();
		actionsRow->setContentsMargins(0, 4, 0, 0);
		actionsRow->setSpacing(6);

		auto *compileBtn = new QPushButton(QStringLiteral("Compile"), content);
		compileBtn->setToolTip(QStringLiteral("Compile Blueprint to C# (F7 / Ctrl+B)"));
		compileBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		connect(compileBtn, &QPushButton::clicked, this, &DetailsPanel::compileRequested);

		auto *attachBtn = new QPushButton(QStringLiteral("Attach to Selected"), content);
		attachBtn->setToolTip(QStringLiteral("Attach compiled component to selected scene node(s)"));
		attachBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		connect(attachBtn, &QPushButton::clicked, this, &DetailsPanel::attachRequested);

		actionsRow->addWidget(compileBtn, 1);
		actionsRow->addWidget(attachBtn, 1);
		root->addLayout(actionsRow);
	}
	else if (m_mode == Mode::Variable)
	{
		const Core::VariableDecl *varDecl = m_model->document().findVariable(m_variableId);
		if (!varDecl)
		{
			m_mode = Mode::ClassSettings;
			rebuildUi();
			return;
		}

		root->addWidget(makeSectionHeader(QStringLiteral("Variable Details"), content));
		auto *form = new QFormLayout();
		configureCompactForm(form);

		Core::VariableDecl copy = *varDecl;
		const bool isArr = Core::isArrayTypeId(copy.typeId);
		const QString baseTypeId = isArr ? Core::arrayElementTypeId(copy.typeId) : copy.typeId;

		auto *nameEdit = new QLineEdit(copy.name, content);
		nameEdit->setMinimumWidth(0);

		auto *typeRow = new QWidget(content);
		typeRow->setMinimumWidth(0);
		typeRow->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		auto *typeRowLayout = new QHBoxLayout(typeRow);
		typeRowLayout->setContentsMargins(0, 0, 0, 0);
		typeRowLayout->setSpacing(4);

		auto *typeCombo = new QComboBox(typeRow);
		configureCompactCombo(typeCombo);
		int selIdx = 0;
		for (const Core::TypeDescriptor *td : m_model->types().allTypes())
		{
			if (!td || td->isExec || td->isWildcard)
				continue;
			typeCombo->addItem(QStringLiteral("%1 (%2)").arg(td->displayName, td->csharpType), td->id);
			if (td->id == baseTypeId)
				selIdx = typeCombo->count() - 1;
		}
		typeCombo->setCurrentIndex(selIdx);

		auto *arrBtn = new QToolButton(typeRow);
		arrBtn->setText(QStringLiteral("[]"));
		arrBtn->setToolTip(QStringLiteral("Array (List<T>)"));
		arrBtn->setCheckable(true);
		arrBtn->setChecked(isArr);
		arrBtn->setAutoRaise(true);
		arrBtn->setProperty("lgCompact", true);
		arrBtn->setFixedSize(24, 22);

		typeRowLayout->addWidget(typeCombo, 1);
		typeRowLayout->addWidget(arrBtn);

		auto *showCb = new QCheckBox(content);
		showCb->setChecked(copy.showInEditor);
		auto *groupEdit = new QLineEdit(copy.category, content);
		groupEdit->setMinimumWidth(0);
		auto *tipEdit = new QLineEdit(copy.tooltip, content);
		tipEdit->setMinimumWidth(0);

		const QString varId = copy.id;
		auto commitVar = [this, varId, nameEdit, typeCombo, arrBtn, showCb, groupEdit, tipEdit](const QJsonValue *newDefault, bool resetDefaultOnTypeChange = false) {
			if (!m_model)
				return;
			const Core::VariableDecl *cur = m_model->document().findVariable(varId);
			if (!cur)
				return;
			Core::VariableDecl updated = *cur;
			if (!nameEdit->text().trimmed().isEmpty())
				updated.name = nameEdit->text().trimmed();
			const QString scalarType = typeCombo->currentData().toString();
			const QString finalType = arrBtn->isChecked() ? Core::makeArrayTypeId(scalarType) : scalarType;
			const bool typeChanged = (updated.typeId != finalType);
			updated.typeId = finalType;
			updated.showInEditor = showCb->isChecked();
			updated.category = groupEdit->text().trimmed();
			updated.tooltip = tipEdit->text().trimmed();
			if (newDefault)
				updated.defaultValue = *newDefault;
			else if (resetDefaultOnTypeChange && typeChanged)
				updated.defaultValue = Core::isArrayTypeId(finalType) ? QJsonValue(QJsonArray{}) : QJsonValue();
			m_updatingFromUi = true;
			m_model->updateVariable(varId, updated);
			m_updatingFromUi = false;
		};

		connect(nameEdit, &QLineEdit::editingFinished, this, [commitVar]() { commitVar(nullptr); });
		connect(typeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, commitVar](int) {
			if (!m_model)
				return;
			commitVar(nullptr, true);
			rebuildUi();
		});
		connect(arrBtn, &QToolButton::toggled, this, [this, commitVar](bool) {
			if (!m_model)
				return;
			commitVar(nullptr, true);
			rebuildUi();
		});
		connect(showCb, &QCheckBox::toggled, this, [commitVar](bool) { commitVar(nullptr); });
		connect(groupEdit, &QLineEdit::editingFinished, this, [commitVar]() { commitVar(nullptr); });
		connect(tipEdit, &QLineEdit::editingFinished, this, [commitVar]() { commitVar(nullptr); });

		form->addRow(QStringLiteral("Name"), nameEdit);
		form->addRow(QStringLiteral("Type"), typeRow);
		form->addRow(QStringLiteral("Show In Editor"), showCb);
		form->addRow(QStringLiteral("Group"), groupEdit);
		form->addRow(QStringLiteral("Tooltip"), tipEdit);

		if (!isArr)
		{
			if (QWidget *defEditor = createValueEditor(copy.typeId, copy.defaultValue, [commitVar](const QJsonValue &val) {
					commitVar(&val);
				}))
			{
				form->addRow(QStringLiteral("Default"), defEditor);
			}
			root->addLayout(form);
		}
		else
		{
			root->addLayout(form);
			if (supportsValueEditor(m_model->types(), baseTypeId))
			{
				auto *itemsHdr = new QHBoxLayout();
				itemsHdr->setContentsMargins(0, 4, 0, 0);
				itemsHdr->setSpacing(4);
				itemsHdr->addWidget(makeSectionHeader(QStringLiteral("Default Items"), content), 1);
				auto *addItemBtn = makeIconToolButton(
					QStringLiteral("+"),
					QStringLiteral("Add Default Item"),
					20,
					content);
				itemsHdr->addWidget(addItemBtn);
				root->addLayout(itemsHdr);

				connect(addItemBtn, &QToolButton::clicked, this, [this, varId, baseTypeId, commitVar]() {
					if (!m_model)
						return;
					const Core::VariableDecl *cur = m_model->document().findVariable(varId);
					if (!cur)
						return;
					QJsonArray arr = cur->defaultValue.toArray();
					arr.append(defaultJsonValueForElement(m_model->types(), baseTypeId));
					const QJsonValue nextVal(arr);
					commitVar(&nextVal);
					rebuildUi();
				});

				const QJsonArray initArr = copy.defaultValue.toArray();
				for (int i = 0; i < initArr.size(); ++i)
				{
					auto *itemRow = new QWidget(content);
					itemRow->setMinimumWidth(0);
					auto *itemLayout = new QHBoxLayout(itemRow);
					itemLayout->setContentsMargins(0, 0, 0, 0);
					itemLayout->setSpacing(4);

					auto *idxLbl = new QLabel(QStringLiteral("[%1]").arg(i), itemRow);
					idxLbl->setProperty("lgRole", QStringLiteral("muted"));
					idxLbl->setMinimumWidth(22);

					QWidget *elemEditor = createValueEditor(baseTypeId, initArr[i], [this, varId, i, commitVar](const QJsonValue &val) {
						if (!m_model)
							return;
						const Core::VariableDecl *cur = m_model->document().findVariable(varId);
						if (!cur)
							return;
						QJsonArray arr = cur->defaultValue.toArray();
						if (i >= 0 && i < arr.size())
						{
							arr[i] = val;
							const QJsonValue nextVal(arr);
							commitVar(&nextVal);
						}
					});

					auto *remBtn = makeIconToolButton(
						QStringLiteral("x"),
						QStringLiteral("Remove Item"),
						20,
						itemRow);
					connect(remBtn, &QToolButton::clicked, this, [this, varId, i, commitVar]() {
						if (!m_model)
							return;
						const Core::VariableDecl *cur = m_model->document().findVariable(varId);
						if (!cur)
							return;
						QJsonArray arr = cur->defaultValue.toArray();
						if (i >= 0 && i < arr.size())
						{
							arr.removeAt(i);
							const QJsonValue nextVal(arr);
							commitVar(&nextVal);
							rebuildUi();
						}
					});

					itemLayout->addWidget(idxLbl);
					if (elemEditor)
						itemLayout->addWidget(elemEditor, 1);
					itemLayout->addWidget(remBtn);
					root->addWidget(itemRow);
				}
			}
		}
	}
	else if (m_mode == Mode::Function)
	{
		const Core::FunctionGraph *fg = m_model->document().findGraph(m_functionGraphId);
		if (!fg || fg->isEventGraph)
		{
			m_mode = Mode::ClassSettings;
			rebuildUi();
			return;
		}

		root->addWidget(makeSectionHeader(QStringLiteral("Function Details"), content));
		auto *form = new QFormLayout();
		configureCompactForm(form);

		const QString graphId = fg->id;
		auto *nameEdit = new QLineEdit(fg->name, content);
		nameEdit->setMinimumWidth(0);
		auto *accessCombo = new QComboBox(content);
		configureCompactCombo(accessCombo);
		accessCombo->addItems({QStringLiteral("private"), QStringLiteral("public"), QStringLiteral("protected")});
		accessCombo->setCurrentText(fg->accessModifier.isEmpty() ? QStringLiteral("private") : fg->accessModifier);

		auto *pureCb = new QCheckBox(content);
		pureCb->setChecked(fg->isPure);

		auto commitMeta = [this, graphId, nameEdit, accessCombo, pureCb]() {
			if (!m_model)
				return;
			const Core::FunctionGraph *cur = m_model->document().findGraph(graphId);
			if (!cur)
				return;
			Core::FunctionGraph updated = *cur;
			if (!nameEdit->text().trimmed().isEmpty())
				updated.name = nameEdit->text().trimmed();
			updated.accessModifier = accessCombo->currentText();
			updated.isPure = pureCb->isChecked();
			m_updatingFromUi = true;
			m_model->updateFunctionGraph(graphId, updated);
			m_updatingFromUi = false;
		};
		connect(nameEdit, &QLineEdit::editingFinished, this, commitMeta);
		connect(accessCombo, &QComboBox::currentTextChanged, this, [commitMeta](const QString &) { commitMeta(); });
		connect(pureCb, &QCheckBox::toggled, this, [commitMeta](bool) { commitMeta(); });

		form->addRow(QStringLiteral("Name"), nameEdit);
		form->addRow(QStringLiteral("Access"), accessCombo);
		form->addRow(QStringLiteral("Pure"), pureCb);
		root->addLayout(form);

		auto addParamSection = [&](const QString &title, bool isOutput, const std::vector<Core::FunctionParam> &params) {
			auto *hdrRow = new QHBoxLayout();
			hdrRow->setContentsMargins(0, 4, 0, 0);
			hdrRow->setSpacing(4);
			hdrRow->addWidget(makeSectionHeader(title, content), 1);
			auto *addParamBtn = makeIconToolButton(
				QStringLiteral("+"),
				isOutput ? QStringLiteral("Add Output Parameter") : QStringLiteral("Add Input Parameter"),
				20,
				content);
			hdrRow->addWidget(addParamBtn);
			root->addLayout(hdrRow);

			connect(addParamBtn, &QToolButton::clicked, this, [this, graphId, isOutput]() {
				if (!m_model)
					return;
				const Core::FunctionGraph *cur = m_model->document().findGraph(graphId);
				if (!cur)
					return;
				Core::FunctionGraph updated = *cur;
				auto &list = isOutput ? updated.outputs : updated.inputs;
				Core::FunctionParam p;
				p.id = QStringLiteral("p_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(8));
				p.typeId = QStringLiteral("core.float");
				p.defaultValue = 0.0;
				const QString base = isOutput ? QStringLiteral("outVal") : QStringLiteral("inVal");
				int idx = static_cast<int>(list.size()) + 1;
				p.name = QStringLiteral("%1%2").arg(base).arg(idx);
				list.push_back(std::move(p));
				m_updatingFromUi = true;
				m_model->updateFunctionGraph(graphId, updated);
				m_updatingFromUi = false;
				rebuildUi();
			});

			for (size_t i = 0; i < params.size(); ++i)
			{
				const Core::FunctionParam &p = params[i];
				const QString paramId = p.id;
				const bool pIsArr = Core::isArrayTypeId(p.typeId);
				const QString pBaseType = pIsArr ? Core::arrayElementTypeId(p.typeId) : p.typeId;
				auto *rowWidget = new QWidget(content);
				rowWidget->setMinimumWidth(0);
				auto *rowLayout = new QHBoxLayout(rowWidget);
				rowLayout->setContentsMargins(0, 0, 0, 0);
				rowLayout->setSpacing(4);

				auto *pNameEdit = new QLineEdit(p.name, rowWidget);
				pNameEdit->setMinimumWidth(48);

				auto *pTypeCombo = new QComboBox(rowWidget);
				configureCompactCombo(pTypeCombo);
				int selIdx = 0;
				for (const Core::TypeDescriptor *td : m_model->types().allTypes())
				{
					if (!td || td->isExec || td->isWildcard)
						continue;
					pTypeCombo->addItem(td->displayName, td->id);
					if (td->id == pBaseType)
						selIdx = pTypeCombo->count() - 1;
				}
				pTypeCombo->setCurrentIndex(selIdx);

				auto *pArrBtn = new QToolButton(rowWidget);
				pArrBtn->setText(QStringLiteral("[]"));
				pArrBtn->setToolTip(QStringLiteral("Array (List<T>)"));
				pArrBtn->setCheckable(true);
				pArrBtn->setChecked(pIsArr);
				pArrBtn->setAutoRaise(true);
				pArrBtn->setProperty("lgCompact", true);
				pArrBtn->setFixedSize(22, 20);

				auto *delBtn = makeIconToolButton(
					QStringLiteral("x"),
					QStringLiteral("Remove Parameter"),
					20,
					rowWidget);

				auto commitParam = [this, graphId, isOutput, paramId, pNameEdit, pTypeCombo, pArrBtn]() {
					if (!m_model)
						return;
					const Core::FunctionGraph *cur = m_model->document().findGraph(graphId);
					if (!cur)
						return;
					Core::FunctionGraph updated = *cur;
					auto &list = isOutput ? updated.outputs : updated.inputs;
					for (Core::FunctionParam &item : list)
					{
						if (item.id == paramId)
						{
							if (!pNameEdit->text().trimmed().isEmpty())
								item.name = pNameEdit->text().trimmed();
							const QString scalar = pTypeCombo->currentData().toString();
							item.typeId = pArrBtn->isChecked() ? Core::makeArrayTypeId(scalar) : scalar;
							break;
						}
					}
					m_updatingFromUi = true;
					m_model->updateFunctionGraph(graphId, updated);
					m_updatingFromUi = false;
				};

				connect(pNameEdit, &QLineEdit::editingFinished, this, commitParam);
				connect(pTypeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [commitParam](int) { commitParam(); });
				connect(pArrBtn, &QToolButton::toggled, this, [commitParam](bool) { commitParam(); });
				connect(delBtn, &QToolButton::clicked, this, [this, graphId, isOutput, paramId]() {
					if (!m_model)
						return;
					const Core::FunctionGraph *cur = m_model->document().findGraph(graphId);
					if (!cur)
						return;
					Core::FunctionGraph updated = *cur;
					auto &list = isOutput ? updated.outputs : updated.inputs;
					list.erase(std::remove_if(list.begin(), list.end(), [&](const Core::FunctionParam &item) {
						return item.id == paramId;
					}), list.end());
					m_updatingFromUi = true;
					m_model->updateFunctionGraph(graphId, updated);
					m_updatingFromUi = false;
					rebuildUi();
				});

				rowLayout->addWidget(pNameEdit, 1);
				rowLayout->addWidget(pTypeCombo, 1);
				rowLayout->addWidget(pArrBtn);
				rowLayout->addWidget(delBtn);
				root->addWidget(rowWidget);
			}
		};

		addParamSection(QStringLiteral("Inputs"), false, fg->inputs);
		addParamSection(QStringLiteral("Outputs"), true, fg->outputs);
	}
	else if (m_mode == Mode::EventDispatcher)
	{
		const Core::EventDispatcherDecl *disp = m_model->document().findEventDispatcher(m_dispatcherId);
		if (!disp)
		{
			m_mode = Mode::ClassSettings;
			rebuildUi();
			return;
		}

		root->addWidget(makeSectionHeader(QStringLiteral("Event Dispatcher"), content));
		auto *form = new QFormLayout();
		configureCompactForm(form);

		const QString dispId = disp->id;
		auto *nameEdit = new QLineEdit(disp->name, content);
		nameEdit->setMinimumWidth(0);
		connect(nameEdit, &QLineEdit::editingFinished, this, [this, dispId, nameEdit]() {
			if (!m_model)
				return;
			const Core::EventDispatcherDecl *cur = m_model->document().findEventDispatcher(dispId);
			if (!cur)
				return;
			Core::EventDispatcherDecl updated = *cur;
			if (!nameEdit->text().trimmed().isEmpty())
				updated.name = nameEdit->text().trimmed();
			m_updatingFromUi = true;
			m_model->updateEventDispatcher(dispId, updated);
			m_updatingFromUi = false;
		});
		form->addRow(QStringLiteral("Name"), nameEdit);
		root->addLayout(form);

		auto *hdrRow = new QHBoxLayout();
		hdrRow->setContentsMargins(0, 4, 0, 0);
		hdrRow->setSpacing(4);
		hdrRow->addWidget(makeSectionHeader(QStringLiteral("Parameters"), content), 1);
		auto *addParamBtn = makeIconToolButton(
			QStringLiteral("+"),
			QStringLiteral("Add Event Parameter"),
			20,
			content);
		hdrRow->addWidget(addParamBtn);
		root->addLayout(hdrRow);

		connect(addParamBtn, &QToolButton::clicked, this, [this, dispId]() {
			if (!m_model)
				return;
			const Core::EventDispatcherDecl *cur = m_model->document().findEventDispatcher(dispId);
			if (!cur)
				return;
			Core::EventDispatcherDecl updated = *cur;
			Core::FunctionParam p;
			p.id = QStringLiteral("ep_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(8));
			p.typeId = QStringLiteral("core.float");
			p.defaultValue = 0.0;
			p.name = QStringLiteral("arg%1").arg(updated.params.size() + 1);
			updated.params.push_back(std::move(p));
			m_updatingFromUi = true;
			m_model->updateEventDispatcher(dispId, updated);
			m_updatingFromUi = false;
			rebuildUi();
		});

		for (const Core::FunctionParam &p : disp->params)
		{
			const QString paramId = p.id;
			const bool pIsArr = Core::isArrayTypeId(p.typeId);
			const QString pBaseType = pIsArr ? Core::arrayElementTypeId(p.typeId) : p.typeId;
			auto *rowWidget = new QWidget(content);
			rowWidget->setMinimumWidth(0);
			auto *rowLayout = new QHBoxLayout(rowWidget);
			rowLayout->setContentsMargins(0, 0, 0, 0);
			rowLayout->setSpacing(4);

			auto *pNameEdit = new QLineEdit(p.name, rowWidget);
			pNameEdit->setMinimumWidth(48);

			auto *pTypeCombo = new QComboBox(rowWidget);
			configureCompactCombo(pTypeCombo);
			int selIdx = 0;
			for (const Core::TypeDescriptor *td : m_model->types().allTypes())
			{
				if (!td || td->isExec || td->isWildcard)
					continue;
				pTypeCombo->addItem(td->displayName, td->id);
				if (td->id == pBaseType)
					selIdx = pTypeCombo->count() - 1;
			}
			pTypeCombo->setCurrentIndex(selIdx);

			auto *pArrBtn = new QToolButton(rowWidget);
			pArrBtn->setText(QStringLiteral("[]"));
			pArrBtn->setToolTip(QStringLiteral("Array (List<T>)"));
			pArrBtn->setCheckable(true);
			pArrBtn->setChecked(pIsArr);
			pArrBtn->setAutoRaise(true);
			pArrBtn->setProperty("lgCompact", true);
			pArrBtn->setFixedSize(22, 20);

			auto *delBtn = makeIconToolButton(
				QStringLiteral("x"),
				QStringLiteral("Remove Parameter"),
				20,
				rowWidget);

			auto commitParam = [this, dispId, paramId, pNameEdit, pTypeCombo, pArrBtn]() {
				if (!m_model)
					return;
				const Core::EventDispatcherDecl *cur = m_model->document().findEventDispatcher(dispId);
				if (!cur)
					return;
				Core::EventDispatcherDecl updated = *cur;
				for (Core::FunctionParam &item : updated.params)
				{
					if (item.id == paramId)
					{
						if (!pNameEdit->text().trimmed().isEmpty())
							item.name = pNameEdit->text().trimmed();
						const QString scalar = pTypeCombo->currentData().toString();
						item.typeId = pArrBtn->isChecked() ? Core::makeArrayTypeId(scalar) : scalar;
						break;
					}
				}
				m_updatingFromUi = true;
				m_model->updateEventDispatcher(dispId, updated);
				m_updatingFromUi = false;
			};

			connect(pNameEdit, &QLineEdit::editingFinished, this, commitParam);
			connect(pTypeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [commitParam](int) { commitParam(); });
			connect(pArrBtn, &QToolButton::toggled, this, [commitParam](bool) { commitParam(); });
			connect(delBtn, &QToolButton::clicked, this, [this, dispId, paramId]() {
				if (!m_model)
					return;
				const Core::EventDispatcherDecl *cur = m_model->document().findEventDispatcher(dispId);
				if (!cur)
					return;
				Core::EventDispatcherDecl updated = *cur;
				updated.params.erase(std::remove_if(updated.params.begin(), updated.params.end(), [&](const Core::FunctionParam &item) {
					return item.id == paramId;
				}), updated.params.end());
				m_updatingFromUi = true;
				m_model->updateEventDispatcher(dispId, updated);
				m_updatingFromUi = false;
				rebuildUi();
			});

			rowLayout->addWidget(pNameEdit, 1);
			rowLayout->addWidget(pTypeCombo, 1);
			rowLayout->addWidget(pArrBtn);
			rowLayout->addWidget(delBtn);
			root->addWidget(rowWidget);
		}
	}
	else if (m_mode == Mode::CommentBox)
	{
		const Core::CommentBox *box = m_model->findCommentBox(m_commentId);
		if (!box)
		{
			m_mode = Mode::ClassSettings;
			rebuildUi();
			return;
		}

		const Core::CommentBox copy = *box;
		root->addWidget(makeSectionHeader(QStringLiteral("Comment Box"), content));
		auto *form = new QFormLayout();
		configureCompactForm(form);

		auto *titleEdit = new QLineEdit(copy.title, content);
		titleEdit->setMinimumWidth(0);

		auto *colorEdit = new QLineEdit(copy.colorHex, content);
		colorEdit->setMinimumWidth(0);
		colorEdit->setMaximumWidth(96);
		colorEdit->setPlaceholderText(QStringLiteral("#52555C"));

		auto *sizeRow = new QWidget(content);
		sizeRow->setMinimumWidth(0);
		sizeRow->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		auto *sizeLayout = new QHBoxLayout(sizeRow);
		sizeLayout->setContentsMargins(0, 0, 0, 0);
		sizeLayout->setSpacing(4);

		auto *wLbl = new QLabel(QStringLiteral("W"), sizeRow);
		wLbl->setProperty("lgRole", QStringLiteral("muted"));
		auto *wSpin = new QDoubleSpinBox(sizeRow);
		wSpin->setRange(160.0, 4000.0);
		wSpin->setDecimals(0);
		wSpin->setSingleStep(20.0);
		wSpin->setKeyboardTracking(false);
		wSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
		wSpin->setMinimumWidth(44);
		wSpin->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		wSpin->setValue(copy.size.width());

		auto *hLbl = new QLabel(QStringLiteral("H"), sizeRow);
		hLbl->setProperty("lgRole", QStringLiteral("muted"));
		auto *hSpin = new QDoubleSpinBox(sizeRow);
		hSpin->setRange(100.0, 4000.0);
		hSpin->setDecimals(0);
		hSpin->setSingleStep(20.0);
		hSpin->setKeyboardTracking(false);
		hSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
		hSpin->setMinimumWidth(44);
		hSpin->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		hSpin->setValue(copy.size.height());

		sizeLayout->addWidget(wLbl);
		sizeLayout->addWidget(wSpin, 1);
		sizeLayout->addWidget(hLbl);
		sizeLayout->addWidget(hSpin, 1);

		auto swatches = std::make_shared<std::vector<ColorSwatchButton *>>();
		auto syncSwatches = [swatches](const QString &hex) {
			const QColor target(hex);
			for (ColorSwatchButton *sw : *swatches)
			{
				const bool match = target.isValid() &&
					QColor(sw->toolTip()).rgb() == target.rgb();
				sw->setChecked(match);
			}
		};

		auto commitBox = [this, cid = copy.id, titleEdit, colorEdit, wSpin, hSpin, syncSwatches]() {
			if (!m_model)
				return;
			const Core::CommentBox *cur = m_model->findCommentBox(cid);
			if (!cur)
				return;
			const QString trimmedHex = colorEdit->text().trimmed();
			const QString col = QColor(trimmedHex).isValid()
				? trimmedHex
				: cur->colorHex;
			syncSwatches(col);
			m_updatingFromUi = true;
			m_model->updateCommentBox(
				cid,
				titleEdit->text(),
				cur->position,
				QSizeF(wSpin->value(), hSpin->value()),
				col);
			m_updatingFromUi = false;
		};

		connect(titleEdit, &QLineEdit::editingFinished, this, commitBox);
		connect(colorEdit, &QLineEdit::editingFinished, this, commitBox);
		connect(wSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [commitBox](double) { commitBox(); });
		connect(hSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [commitBox](double) { commitBox(); });

		auto *swatchRow = new QWidget(content);
		swatchRow->setMinimumWidth(0);
		auto *swatchLayout = new QHBoxLayout(swatchRow);
		swatchLayout->setContentsMargins(0, 0, 0, 0);
		swatchLayout->setSpacing(3);
		for (const char *hex : {"#52555C", "#47809D", "#487556", "#687042", "#8C6838", "#854848"})
		{
			const QString hexStr = QString::fromLatin1(hex);
			auto *btn = new ColorSwatchButton(QColor(hexStr), swatchRow);
			btn->setToolTip(hexStr);
			swatches->push_back(btn);
			connect(btn, &QAbstractButton::clicked, this, [colorEdit, hexStr, swatches, btn, commitBox]() {
				for (ColorSwatchButton *other : *swatches)
					other->setChecked(other == btn);
				colorEdit->setText(hexStr);
				commitBox();
			});
			swatchLayout->addWidget(btn);
		}
		swatchLayout->addStretch(1);
		syncSwatches(copy.colorHex);

		form->addRow(QStringLiteral("Title"), titleEdit);
		form->addRow(QStringLiteral("Color"), swatchRow);
		form->addRow(QStringLiteral("Hex"), colorEdit);
		form->addRow(QStringLiteral("Size"), sizeRow);
		root->addLayout(form);

		auto *footerRow = new QHBoxLayout();
		footerRow->setContentsMargins(0, 2, 0, 0);
		footerRow->addStretch(1);
		auto *delBtn = new QPushButton(QStringLiteral("Delete Comment"), content);
		connect(delBtn, &QPushButton::clicked, this, [this, cid = copy.id]() {
			if (!m_model)
				return;
			m_model->removeCommentBox(cid);
			inspectClassSettings();
		});
		footerRow->addWidget(delBtn);
		root->addLayout(footerRow);
	}
	else if (m_mode == Mode::Node)
	{
		const Core::NodeInstance *node = m_model->activeGraph().findNode(static_cast<quint64>(m_nodeId));
		if (!node)
		{
			m_mode = Mode::ClassSettings;
			rebuildUi();
			return;
		}
		const Core::NodeDescriptor *desc = m_model->catalog().findNode(node->descriptorId);

		root->addWidget(makeSectionHeader(m_model->nodeCaption(m_nodeId), content));
		if (desc)
		{
			auto *catLbl = new QLabel(desc->category, content);
			catLbl->setProperty("lgRole", QStringLiteral("muted"));
			catLbl->setMinimumWidth(0);
			catLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Minimum);
			catLbl->setWordWrap(true);
			root->addWidget(catLbl);

			if (!desc->tooltip.isEmpty())
			{
				auto *tipLbl = new QLabel(desc->tooltip, content);
				tipLbl->setMinimumWidth(0);
				tipLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Minimum);
				tipLbl->setWordWrap(true);
				root->addWidget(tipLbl);
			}
		}

		// Editable node properties
		auto *propForm = new QFormLayout();
		configureCompactForm(propForm);
		bool hasProps = false;

		if (node->descriptorId == QStringLiteral("core.var.get") ||
			node->descriptorId == QStringLiteral("core.var.set"))
		{
			auto *varCombo = new QComboBox(content);
			configureCompactCombo(varCombo);
			const QString curVarId = node->properties.value(QStringLiteral("variableId")).toString();
			int selIdx = -1;
			for (const Core::VariableDecl &v : m_model->document().variables)
			{
				varCombo->addItem(v.name, v.id);
				if (v.id == curVarId || v.name == curVarId)
					selIdx = varCombo->count() - 1;
			}
			if (selIdx >= 0)
				varCombo->setCurrentIndex(selIdx);
			connect(varCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, varCombo](int) {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("variableId"), varCombo->currentData().toString());
				m_updatingFromUi = false;
				rebuildUi();
			});
			propForm->addRow(QStringLiteral("Variable"), varCombo);
			hasProps = true;
		}

		if (node->descriptorId == QStringLiteral("core.logic.compare_float") ||
			node->descriptorId == QStringLiteral("core.logic.compare_int"))
		{
			auto *opCombo = new QComboBox(content);
			configureCompactCombo(opCombo);
			opCombo->addItems({QStringLiteral("=="), QStringLiteral("!="), QStringLiteral("<"), QStringLiteral("<="), QStringLiteral(">"), QStringLiteral(">=")});
			const QString defOp = desc ? desc->defaultProperties.value(QStringLiteral("op")).toString(QStringLiteral(">")) : QStringLiteral(">");
			opCombo->setCurrentText(node->properties.value(QStringLiteral("op")).toString(defOp));
			connect(opCombo, &QComboBox::currentTextChanged, this, [this](const QString &op) {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("op"), op);
				m_updatingFromUi = false;
			});
			propForm->addRow(QStringLiteral("Operator"), opCombo);
			hasProps = true;
		}

		if (node->descriptorId == QStringLiteral("core.event.custom"))
		{
			auto *methodEdit = new QLineEdit(node->properties.value(QStringLiteral("methodName")).toString(QStringLiteral("OnCustomEvent")), content);
			methodEdit->setMinimumWidth(0);
			auto *accessCombo = new QComboBox(content);
			configureCompactCombo(accessCombo);
			accessCombo->addItems({QStringLiteral("public"), QStringLiteral("private"), QStringLiteral("protected")});
			accessCombo->setCurrentText(node->properties.value(QStringLiteral("accessModifier")).toString(QStringLiteral("public")));
			auto *paramsEdit = new QLineEdit(node->properties.value(QStringLiteral("params")).toString(), content);
			paramsEdit->setMinimumWidth(0);
			connect(methodEdit, &QLineEdit::editingFinished, this, [this, methodEdit]() {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("methodName"), methodEdit->text().trimmed());
				m_updatingFromUi = false;
			});
			connect(accessCombo, &QComboBox::currentTextChanged, this, [this](const QString &acc) {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("accessModifier"), acc);
				m_updatingFromUi = false;
			});
			connect(paramsEdit, &QLineEdit::editingFinished, this, [this, paramsEdit]() {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("params"), paramsEdit->text().trimmed());
				m_updatingFromUi = false;
			});
			propForm->addRow(QStringLiteral("Method Name"), methodEdit);
			propForm->addRow(QStringLiteral("Access"), accessCombo);
			propForm->addRow(QStringLiteral("Parameters"), paramsEdit);
			hasProps = true;
		}

		if (node->descriptorId == QStringLiteral("core.event.call_dispatcher") ||
			node->descriptorId == QStringLiteral("core.event.bind_dispatcher"))
		{
			auto *dispCombo = new QComboBox(content);
			configureCompactCombo(dispCombo);
			const QString curDispId = node->properties.value(QStringLiteral("dispatcherId")).toString();
			int selIdx = -1;
			for (const Core::EventDispatcherDecl &d : m_model->document().eventDispatchers)
			{
				dispCombo->addItem(d.name, d.id);
				if (d.id == curDispId || d.name == curDispId)
					selIdx = dispCombo->count() - 1;
			}
			if (selIdx >= 0)
				dispCombo->setCurrentIndex(selIdx);
			connect(dispCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, dispCombo](int) {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("dispatcherId"), dispCombo->currentData().toString());
				m_updatingFromUi = false;
				rebuildUi();
			});
			propForm->addRow(QStringLiteral("Event"), dispCombo);
			hasProps = true;
		}

		if (node->descriptorId == QStringLiteral("core.flow.sequence"))
		{
			auto *pinSpin = new QSpinBox(content);
			pinSpin->setRange(2, 32);
			pinSpin->setKeyboardTracking(false);
			pinSpin->setMinimumWidth(0);
			pinSpin->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
			pinSpin->setValue(std::clamp(node->properties.value(QStringLiteral("pinCount")).toInt(2), 2, 32));
			connect(pinSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int count) {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("pinCount"), count);
				m_updatingFromUi = false;
			});
			propForm->addRow(QStringLiteral("Output Pins"), pinSpin);
			hasProps = true;
		}

		if (node->descriptorId == QStringLiteral("core.flow.switch_string"))
		{
			auto *csCb = new QCheckBox(content);
			csCb->setChecked(node->properties.value(QStringLiteral("caseSensitive")).toBool(true));
			connect(csCb, &QCheckBox::toggled, this, [this](bool checked) {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("caseSensitive"), checked);
				m_updatingFromUi = false;
			});
			propForm->addRow(QStringLiteral("Case Sensitive"), csCb);
			hasProps = true;
		}

		if (node->descriptorId == QStringLiteral("core.flow.switch_enum"))
		{
			auto *enumCombo = new QComboBox(content);
			configureCompactCombo(enumCombo);
			const QString curEnumId = node->properties.value(QStringLiteral("enumTypeId")).toString();
			int selIdx = -1;
			for (const Core::TypeDescriptor *td : m_model->types().allTypes())
			{
				if (!td || td->valueEditorKind != QStringLiteral("enum"))
					continue;
				enumCombo->addItem(td->displayName, td->id);
				if (td->id == curEnumId)
					selIdx = enumCombo->count() - 1;
			}
			if (selIdx >= 0)
				enumCombo->setCurrentIndex(selIdx);
			connect(enumCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, enumCombo](int) {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("enumTypeId"), enumCombo->currentData().toString());
				m_updatingFromUi = false;
				rebuildUi();
			});
			propForm->addRow(QStringLiteral("Enum Type"), enumCombo);
			hasProps = true;
		}

		if (node->descriptorId == QStringLiteral("core.flow.cast"))
		{
			auto *castCombo = new QComboBox(content);
			configureCompactCombo(castCombo);
			const QString curTarget = node->properties.value(QStringLiteral("targetTypeId")).toString();
			int selIdx = -1;
			for (const Core::TypeDescriptor *td : m_model->types().allTypes())
			{
				if (!td || !m_model->types().isReferenceType(td->id))
					continue;
				castCombo->addItem(QStringLiteral("%1 (%2)").arg(td->displayName, td->csharpType), td->id);
				if (td->id == curTarget)
					selIdx = castCombo->count() - 1;
			}
			if (selIdx >= 0)
				castCombo->setCurrentIndex(selIdx);
			connect(castCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, castCombo](int) {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("targetTypeId"), castCombo->currentData().toString());
				m_updatingFromUi = false;
				rebuildUi();
			});
			propForm->addRow(QStringLiteral("Target Type"), castCombo);
			hasProps = true;
		}

		if (Core::isGenericArrayNodeId(node->descriptorId))
		{
			auto *elemCombo = new QComboBox(content);
			configureCompactCombo(elemCombo);
			elemCombo->addItem(QStringLiteral("Wildcard (Auto)"), QString());
			const QString curElem = node->properties.value(QStringLiteral("elementTypeId")).toString();
			int selIdx = 0;
			for (const Core::TypeDescriptor *td : m_model->types().allTypes())
			{
				if (!td || td->isExec || td->isWildcard)
					continue;
				elemCombo->addItem(QStringLiteral("%1 (%2)").arg(td->displayName, td->csharpType), td->id);
				if (td->id == curElem)
					selIdx = elemCombo->count() - 1;
			}
			elemCombo->setCurrentIndex(selIdx);
			connect(elemCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, elemCombo](int) {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("elementTypeId"), elemCombo->currentData().toString());
				m_updatingFromUi = false;
				rebuildUi();
			});
			propForm->addRow(QStringLiteral("Element Type"), elemCombo);
			hasProps = true;

			if (node->descriptorId == QStringLiteral("core.array.make"))
			{
				auto *countSpin = new QSpinBox(content);
				countSpin->setRange(0, 32);
				countSpin->setKeyboardTracking(false);
				countSpin->setMinimumWidth(0);
				countSpin->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
				countSpin->setValue(std::clamp(node->properties.value(QStringLiteral("itemCount")).toInt(2), 0, 32));
				connect(countSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int count) {
					if (!m_model)
						return;
					m_updatingFromUi = true;
					m_model->setNodeProperty(m_nodeId, QStringLiteral("itemCount"), count);
					m_updatingFromUi = false;
					rebuildUi();
				});
				propForm->addRow(QStringLiteral("Items"), countSpin);
			}
		}

		if (hasProps)
			root->addLayout(propForm);

		if (node->descriptorId == QStringLiteral("core.flow.switch_int") ||
			node->descriptorId == QStringLiteral("core.flow.switch_string") ||
			node->descriptorId == QStringLiteral("core.flow.switch_enum"))
		{
			const QJsonArray curCases = node->properties.value(QStringLiteral("cases")).toArray();
			const Core::TypeDescriptor *enumTd = (node->descriptorId == QStringLiteral("core.flow.switch_enum"))
				? m_model->types().findType(node->properties.value(QStringLiteral("enumTypeId")).toString())
				: nullptr;

			auto *casesHdr = new QHBoxLayout();
			casesHdr->setContentsMargins(0, 4, 0, 0);
			casesHdr->setSpacing(4);
			casesHdr->addWidget(makeSectionHeader(QStringLiteral("Cases"), content), 1);
			auto *addCaseBtn = makeIconToolButton(
				QStringLiteral("+"),
				QStringLiteral("Add Switch Case"),
				20,
				content);
			casesHdr->addWidget(addCaseBtn);
			root->addLayout(casesHdr);

			connect(addCaseBtn, &QToolButton::clicked, this, [this, descId = node->descriptorId, enumTd]() {
				if (!m_model)
					return;
				const Core::NodeInstance *cur = m_model->activeGraph().findNode(static_cast<quint64>(m_nodeId));
				if (!cur)
					return;
				QJsonArray cases = cur->properties.value(QStringLiteral("cases")).toArray();
				if (descId == QStringLiteral("core.flow.switch_int"))
				{
					int nextVal = 0;
					if (!cases.isEmpty())
						nextVal = cases.last().toInt(0) + 1;
					cases.append(nextVal);
				}
				else if (descId == QStringLiteral("core.flow.switch_enum"))
				{
					QString nextVal = QStringLiteral("VALUE");
					if (enumTd && !enumTd->enumValues.isEmpty())
					{
						nextVal = enumTd->enumValues.first();
						for (const QString &ev : enumTd->enumValues)
						{
							bool used = false;
							for (const QJsonValue &existing : cases)
							{
								if (existing.toString() == ev)
								{
									used = true;
									break;
								}
							}
							if (!used)
							{
								nextVal = ev;
								break;
							}
						}
					}
					cases.append(nextVal);
				}
				else
				{
					cases.append(QStringLiteral("Case_%1").arg(cases.size()));
				}
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("cases"), cases);
				m_updatingFromUi = false;
				rebuildUi();
			});

			for (int i = 0; i < curCases.size(); ++i)
			{
				auto *rowWidget = new QWidget(content);
				rowWidget->setMinimumWidth(0);
				auto *rowLayout = new QHBoxLayout(rowWidget);
				rowLayout->setContentsMargins(0, 0, 0, 0);
				rowLayout->setSpacing(4);

				QWidget *editorWidget = nullptr;
				if (node->descriptorId == QStringLiteral("core.flow.switch_int"))
				{
					auto *sb = new QSpinBox(rowWidget);
					sb->setRange(-10000000, 10000000);
					sb->setKeyboardTracking(false);
					sb->setMinimumWidth(0);
					sb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
					sb->setValue(curCases[i].toInt(0));
					connect(sb, qOverload<int>(&QSpinBox::valueChanged), this, [this, i](int v) {
						if (!m_model)
							return;
						const Core::NodeInstance *cur = m_model->activeGraph().findNode(static_cast<quint64>(m_nodeId));
						if (!cur)
							return;
						QJsonArray cases = cur->properties.value(QStringLiteral("cases")).toArray();
						if (i < cases.size())
						{
							cases[i] = v;
							m_updatingFromUi = true;
							m_model->setNodeProperty(m_nodeId, QStringLiteral("cases"), cases);
							m_updatingFromUi = false;
						}
					});
					editorWidget = sb;
				}
				else if (node->descriptorId == QStringLiteral("core.flow.switch_enum"))
				{
					auto *cb = new QComboBox(rowWidget);
					cb->setEditable(true);
					configureCompactCombo(cb);
					if (enumTd && !enumTd->enumValues.isEmpty())
						cb->addItems(enumTd->enumValues);
					cb->setCurrentText(curCases[i].toString());
					auto commitEnumCase = [this, i, cb]() {
						if (!m_model)
							return;
						const Core::NodeInstance *cur = m_model->activeGraph().findNode(static_cast<quint64>(m_nodeId));
						if (!cur)
							return;
						QJsonArray cases = cur->properties.value(QStringLiteral("cases")).toArray();
						if (i < cases.size())
						{
							const QString member = cb->currentText().trimmed();
							if (!member.isEmpty() && cases[i].toString() != member)
							{
								cases[i] = member;
								m_updatingFromUi = true;
								m_model->setNodeProperty(m_nodeId, QStringLiteral("cases"), cases);
								m_updatingFromUi = false;
							}
						}
					};
					connect(cb, qOverload<int>(&QComboBox::activated), this, [commitEnumCase](int) { commitEnumCase(); });
					if (cb->lineEdit())
						connect(cb->lineEdit(), &QLineEdit::editingFinished, this, commitEnumCase);
					editorWidget = cb;
				}
				else
				{
					auto *le = new QLineEdit(curCases[i].toString(), rowWidget);
					le->setMinimumWidth(0);
					le->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
					connect(le, &QLineEdit::editingFinished, this, [this, i, le]() {
						if (!m_model)
							return;
						const Core::NodeInstance *cur = m_model->activeGraph().findNode(static_cast<quint64>(m_nodeId));
						if (!cur)
							return;
						QJsonArray cases = cur->properties.value(QStringLiteral("cases")).toArray();
						if (i < cases.size() && cases[i].toString() != le->text())
						{
							cases[i] = le->text();
							m_updatingFromUi = true;
							m_model->setNodeProperty(m_nodeId, QStringLiteral("cases"), cases);
							m_updatingFromUi = false;
						}
					});
					editorWidget = le;
				}

				auto *delBtn = makeIconToolButton(
					QStringLiteral("x"),
					QStringLiteral("Remove Case"),
					20,
					rowWidget);
				connect(delBtn, &QToolButton::clicked, this, [this, i]() {
					if (!m_model)
						return;
					m_updatingFromUi = true;
					m_model->removeSwitchCaseAt(m_nodeId, i);
					m_updatingFromUi = false;
					rebuildUi();
				});

				rowLayout->addWidget(editorWidget, 1);
				rowLayout->addWidget(delBtn);
				root->addWidget(rowWidget);
			}
		}

		// Unconnected Data Input pin editors
		const auto inPins = m_model->resolvedPins(m_nodeId, QtNodes::PortType::In);
		auto *pinForm = new QFormLayout();
		configureCompactForm(pinForm);
		int editablePins = 0;

		for (size_t i = 0; i < inPins.size(); ++i)
		{
			const Core::PinDescriptor &pin = inPins[i];
			if (pin.kind != Core::PinKind::Data)
				continue;
			if (!m_model->connections(m_nodeId, QtNodes::PortType::In, static_cast<QtNodes::PortIndex>(i)).empty())
				continue;

			const QJsonValue curVal = node->pinDefaultValues.contains(pin.id)
				? node->pinDefaultValues.value(pin.id)
				: pin.defaultValue;

			if (QWidget *editor = createValueEditor(pin.typeId, curVal, [this, pinId = pin.id](const QJsonValue &val) {
					if (!m_model)
						return;
					m_model->setPinDefaultValue(m_nodeId, pinId, val);
				}))
			{
				pinForm->addRow(pin.displayName, editor);
				++editablePins;
			}
		}

		if (editablePins > 0)
		{
			root->addWidget(makeSectionHeader(QStringLiteral("Input Defaults"), content));
			root->addLayout(pinForm);
		}
	}

	root->addStretch(1);
	m_scroll->setWidget(content);
}

} // namespace LogicGraph::Editor
