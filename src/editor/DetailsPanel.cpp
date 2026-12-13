#include "DetailsPanel.h"
#include "BlueprintGraphModel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QUuid>
#include <QVBoxLayout>

#include <array>
#include <cmath>
#include <memory>

namespace LogicGraph::Editor
{

namespace
{

QLabel *makeSectionHeader(const QString &text, QWidget *parent)
{
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(QStringLiteral(
		"QLabel { color: #8fb4ea; font-weight: 700; font-size: 11px; "
		"padding-top: 6px; padding-bottom: 2px; border-bottom: 1px solid #323844; }"));
	return lbl;
}

} // namespace

DetailsPanel::DetailsPanel(BlueprintGraphModel *model, QWidget *parent)
	: QWidget(parent)
	, m_model(model)
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);

	m_scroll = new QScrollArea(this);
	m_scroll->setWidgetResizable(true);
	m_scroll->setFrameShape(QFrame::NoFrame);
	root->addWidget(m_scroll);

	if (m_model)
	{
		connect(m_model, &BlueprintGraphModel::variablesChanged, this, &DetailsPanel::refresh);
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
		connect(m_model, &QtNodes::AbstractGraphModel::modelReset, this, &DetailsPanel::inspectClassSettings);
	}

	rebuildUi();
}

void DetailsPanel::inspectNode(QtNodes::NodeId nodeId)
{
	if (m_model && m_model->nodeExists(nodeId))
	{
		m_mode = Mode::Node;
		m_nodeId = nodeId;
		m_variableId.clear();
		m_functionGraphId.clear();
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

	if (typeId == QStringLiteral("unigine.input_key"))
	{
		auto *combo = new QComboBox();
		combo->setEditable(true);
		combo->addItems({
			QStringLiteral("SPACE"), QStringLiteral("W"), QStringLiteral("A"),
			QStringLiteral("S"), QStringLiteral("D"), QStringLiteral("E"),
			QStringLiteral("R"), QStringLiteral("F"), QStringLiteral("Q"),
			QStringLiteral("ESC"), QStringLiteral("RETURN"), QStringLiteral("ANY_SHIFT"),
			QStringLiteral("ANY_CTRL"), QStringLiteral("UP"), QStringLiteral("DOWN"),
			QStringLiteral("LEFT"), QStringLiteral("RIGHT")
		});
		const QString cur = initialValue.toString(QStringLiteral("SPACE"));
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

	const Core::TypeDescriptor *td = m_model ? m_model->types().findType(typeId) : nullptr;
	if (td && td->valueEditorKind == QStringLiteral("enum"))
	{
		auto *le = new QLineEdit(initialValue.toString());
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
	auto *root = new QVBoxLayout(content);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(8);

	if (!m_model)
	{
		m_scroll->setWidget(content);
		return;
	}

	if (m_mode == Mode::ClassSettings)
	{
		root->addWidget(makeSectionHeader(QStringLiteral("Class Settings"), content));
		auto *form = new QFormLayout();
		form->setSpacing(6);

		auto *classEdit = new QLineEdit(m_model->document().className, content);
		auto *nsEdit = new QLineEdit(m_model->document().namespaceName, content);
		auto *baseEdit = new QLineEdit(m_model->document().baseClass, content);

		auto applyClass = [this, classEdit, nsEdit, baseEdit]() {
			if (!m_model)
				return;
			m_updatingFromUi = true;
			m_model->setClassSettings(classEdit->text(), nsEdit->text(), baseEdit->text());
			m_updatingFromUi = false;
		};
		connect(classEdit, &QLineEdit::editingFinished, this, applyClass);
		connect(nsEdit, &QLineEdit::editingFinished, this, applyClass);
		connect(baseEdit, &QLineEdit::editingFinished, this, applyClass);

		form->addRow(QStringLiteral("Class Name"), classEdit);
		form->addRow(QStringLiteral("Namespace"), nsEdit);
		form->addRow(QStringLiteral("Base Class"), baseEdit);
		root->addLayout(form);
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
		form->setSpacing(6);

		Core::VariableDecl copy = *varDecl;
		auto *nameEdit = new QLineEdit(copy.name, content);
		auto *typeCombo = new QComboBox(content);
		int selIdx = 0;
		for (const Core::TypeDescriptor *td : m_model->types().allTypes())
		{
			if (!td || td->isExec || td->isWildcard)
				continue;
			typeCombo->addItem(QStringLiteral("%1 (%2)").arg(td->displayName, td->csharpType), td->id);
			if (td->id == copy.typeId)
				selIdx = typeCombo->count() - 1;
		}
		typeCombo->setCurrentIndex(selIdx);

		auto *showCb = new QCheckBox(content);
		showCb->setChecked(copy.showInEditor);
		auto *groupEdit = new QLineEdit(copy.category, content);
		auto *tipEdit = new QLineEdit(copy.tooltip, content);

		const QString varId = copy.id;
		auto commitVar = [this, varId, nameEdit, typeCombo, showCb, groupEdit, tipEdit](const QJsonValue *newDefault) {
			if (!m_model)
				return;
			const Core::VariableDecl *cur = m_model->document().findVariable(varId);
			if (!cur)
				return;
			Core::VariableDecl updated = *cur;
			if (!nameEdit->text().trimmed().isEmpty())
				updated.name = nameEdit->text().trimmed();
			updated.typeId = typeCombo->currentData().toString();
			updated.showInEditor = showCb->isChecked();
			updated.category = groupEdit->text().trimmed();
			updated.tooltip = tipEdit->text().trimmed();
			if (newDefault)
				updated.defaultValue = *newDefault;
			m_updatingFromUi = true;
			m_model->updateVariable(varId, updated);
			m_updatingFromUi = false;
		};

		connect(nameEdit, &QLineEdit::editingFinished, this, [commitVar]() { commitVar(nullptr); });
		connect(typeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, commitVar](int) {
			if (!m_model)
				return;
			commitVar(nullptr);
			rebuildUi();
		});
		connect(showCb, &QCheckBox::toggled, this, [commitVar](bool) { commitVar(nullptr); });
		connect(groupEdit, &QLineEdit::editingFinished, this, [commitVar]() { commitVar(nullptr); });
		connect(tipEdit, &QLineEdit::editingFinished, this, [commitVar]() { commitVar(nullptr); });

		form->addRow(QStringLiteral("Name"), nameEdit);
		form->addRow(QStringLiteral("Type"), typeCombo);
		form->addRow(QStringLiteral("Show In Editor"), showCb);
		form->addRow(QStringLiteral("Group"), groupEdit);
		form->addRow(QStringLiteral("Tooltip"), tipEdit);

		if (QWidget *defEditor = createValueEditor(copy.typeId, copy.defaultValue, [commitVar](const QJsonValue &val) {
				commitVar(&val);
			}))
		{
			form->addRow(QStringLiteral("Default"), defEditor);
		}
		root->addLayout(form);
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
		form->setSpacing(6);

		const QString graphId = fg->id;
		auto *nameEdit = new QLineEdit(fg->name, content);
		auto *accessCombo = new QComboBox(content);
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
			hdrRow->addWidget(makeSectionHeader(title, content), 1);
			auto *addParamBtn = new QPushButton(QStringLiteral("+"), content);
			addParamBtn->setFixedSize(22, 20);
			hdrRow->addWidget(addParamBtn);
			root->addLayout(hdrRow);

			connect(addParamBtn, &QPushButton::clicked, this, [this, graphId, isOutput]() {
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
				auto *rowWidget = new QWidget(content);
				auto *rowLayout = new QHBoxLayout(rowWidget);
				rowLayout->setContentsMargins(0, 0, 0, 0);
				rowLayout->setSpacing(4);

				auto *pNameEdit = new QLineEdit(p.name, rowWidget);
				pNameEdit->setMinimumWidth(72);

				auto *pTypeCombo = new QComboBox(rowWidget);
				int selIdx = 0;
				for (const Core::TypeDescriptor *td : m_model->types().allTypes())
				{
					if (!td || td->isExec || td->isWildcard)
						continue;
					pTypeCombo->addItem(td->displayName, td->id);
					if (td->id == p.typeId)
						selIdx = pTypeCombo->count() - 1;
				}
				pTypeCombo->setCurrentIndex(selIdx);

				auto *delBtn = new QPushButton(QStringLiteral("x"), rowWidget);
				delBtn->setFixedSize(20, 20);

				auto commitParam = [this, graphId, isOutput, paramId, pNameEdit, pTypeCombo]() {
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
							item.typeId = pTypeCombo->currentData().toString();
							break;
						}
					}
					m_updatingFromUi = true;
					m_model->updateFunctionGraph(graphId, updated);
					m_updatingFromUi = false;
				};

				connect(pNameEdit, &QLineEdit::editingFinished, this, commitParam);
				connect(pTypeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [commitParam](int) { commitParam(); });
				connect(delBtn, &QPushButton::clicked, this, [this, graphId, isOutput, paramId]() {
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
				rowLayout->addWidget(delBtn);
				root->addWidget(rowWidget);
			}
		};

		addParamSection(QStringLiteral("Inputs"), false, fg->inputs);
		addParamSection(QStringLiteral("Outputs"), true, fg->outputs);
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
		form->setSpacing(6);

		auto *titleEdit = new QLineEdit(copy.title, content);
		auto *colorEdit = new QLineEdit(copy.colorHex, content);
		auto *wSpin = new QDoubleSpinBox(content);
		wSpin->setRange(160.0, 4000.0);
		wSpin->setDecimals(0);
		wSpin->setSingleStep(20.0);
		wSpin->setValue(copy.size.width());

		auto *hSpin = new QDoubleSpinBox(content);
		hSpin->setRange(100.0, 4000.0);
		hSpin->setDecimals(0);
		hSpin->setSingleStep(20.0);
		hSpin->setValue(copy.size.height());

		auto commitBox = [this, cid = copy.id, titleEdit, colorEdit, wSpin, hSpin]() {
			if (!m_model)
				return;
			const Core::CommentBox *cur = m_model->findCommentBox(cid);
			if (!cur)
				return;
			const QString col = QColor(colorEdit->text().trimmed()).isValid()
				? colorEdit->text().trimmed()
				: cur->colorHex;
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
		auto *swatchLayout = new QHBoxLayout(swatchRow);
		swatchLayout->setContentsMargins(0, 0, 0, 0);
		swatchLayout->setSpacing(4);
		for (const char *hex : {"#3B4A62", "#2B527A", "#2D6B58", "#4C6B32", "#7D5B24", "#6E3556"})
		{
			const QString hexStr = QString::fromLatin1(hex);
			auto *btn = new QPushButton(swatchRow);
			btn->setFixedSize(22, 18);
			btn->setToolTip(hexStr);
			btn->setStyleSheet(QStringLiteral("QPushButton { background: %1; border: 1px solid #6b7688; border-radius: 3px; }").arg(hexStr));
			connect(btn, &QPushButton::clicked, this, [colorEdit, hexStr, commitBox]() {
				colorEdit->setText(hexStr);
				commitBox();
			});
			swatchLayout->addWidget(btn);
		}
		swatchLayout->addStretch(1);

		form->addRow(QStringLiteral("Title"), titleEdit);
		form->addRow(QStringLiteral("Presets"), swatchRow);
		form->addRow(QStringLiteral("Color Hex"), colorEdit);
		form->addRow(QStringLiteral("Width"), wSpin);
		form->addRow(QStringLiteral("Height"), hSpin);
		root->addLayout(form);

		auto *delBtn = new QPushButton(QStringLiteral("Delete Comment"), content);
		connect(delBtn, &QPushButton::clicked, this, [this, cid = copy.id]() {
			if (!m_model)
				return;
			m_model->removeCommentBox(cid);
			inspectClassSettings();
		});
		root->addWidget(delBtn);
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
			catLbl->setStyleSheet(QStringLiteral("QLabel { color: #8c96a8; font-size: 10px; }"));
			root->addWidget(catLbl);

			if (!desc->tooltip.isEmpty())
			{
				auto *tipLbl = new QLabel(desc->tooltip, content);
				tipLbl->setWordWrap(true);
				tipLbl->setStyleSheet(QStringLiteral("QLabel { color: #b5bfd1; font-size: 11px; }"));
				root->addWidget(tipLbl);
			}
		}

		// Editable node properties
		auto *propForm = new QFormLayout();
		propForm->setSpacing(6);
		bool hasProps = false;

		if (node->descriptorId == QStringLiteral("core.var.get") ||
			node->descriptorId == QStringLiteral("core.var.set"))
		{
			auto *varCombo = new QComboBox(content);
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
			auto *paramsEdit = new QLineEdit(node->properties.value(QStringLiteral("params")).toString(), content);
			connect(methodEdit, &QLineEdit::editingFinished, this, [this, methodEdit]() {
				if (!m_model)
					return;
				m_updatingFromUi = true;
				m_model->setNodeProperty(m_nodeId, QStringLiteral("methodName"), methodEdit->text().trimmed());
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
			propForm->addRow(QStringLiteral("Parameters"), paramsEdit);
			hasProps = true;
		}

		if (hasProps)
			root->addLayout(propForm);

		// Unconnected Data Input pin editors
		const auto inPins = m_model->resolvedPins(m_nodeId, QtNodes::PortType::In);
		auto *pinForm = new QFormLayout();
		pinForm->setSpacing(6);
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
