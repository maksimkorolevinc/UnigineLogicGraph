#pragma once

#include <QtNodes/NodeData>

#include <QString>
#include <QVector3D>

namespace LogicGraph
{

class ExecData final : public QtNodes::NodeData
{
public:
	ExecData() = default;

	QtNodes::NodeDataType type() const override
	{
		return QtNodes::NodeDataType{QStringLiteral("exec"), QStringLiteral("Exec")};
	}
};

class FloatData final : public QtNodes::NodeData
{
public:
	FloatData() = default;
	explicit FloatData(double value) : m_value(value) {}

	QtNodes::NodeDataType type() const override
	{
		return QtNodes::NodeDataType{QStringLiteral("float"), QStringLiteral("Float")};
	}

	double value() const { return m_value; }
	QString toDisplayString() const { return QString::number(m_value, 'g', 6); }

private:
	double m_value = 0.0;
};

class IntData final : public QtNodes::NodeData
{
public:
	IntData() = default;
	explicit IntData(int value) : m_value(value) {}

	QtNodes::NodeDataType type() const override
	{
		return QtNodes::NodeDataType{QStringLiteral("int"), QStringLiteral("Int")};
	}

	int value() const { return m_value; }
	QString toDisplayString() const { return QString::number(m_value); }

private:
	int m_value = 0;
};

class BoolData final : public QtNodes::NodeData
{
public:
	BoolData() = default;
	explicit BoolData(bool value) : m_value(value) {}

	QtNodes::NodeDataType type() const override
	{
		return QtNodes::NodeDataType{QStringLiteral("bool"), QStringLiteral("Bool")};
	}

	bool value() const { return m_value; }
	QString toDisplayString() const { return m_value ? QStringLiteral("true") : QStringLiteral("false"); }

private:
	bool m_value = false;
};

class StringData final : public QtNodes::NodeData
{
public:
	StringData() = default;
	explicit StringData(QString value) : m_value(std::move(value)) {}

	QtNodes::NodeDataType type() const override
	{
		return QtNodes::NodeDataType{QStringLiteral("string"), QStringLiteral("String")};
	}

	const QString &value() const { return m_value; }

private:
	QString m_value;
};

class Vec3Data final : public QtNodes::NodeData
{
public:
	Vec3Data() = default;
	Vec3Data(double x, double y, double z) : m_x(x), m_y(y), m_z(z) {}

	QtNodes::NodeDataType type() const override
	{
		return QtNodes::NodeDataType{QStringLiteral("vec3"), QStringLiteral("Vec3")};
	}

	double x() const { return m_x; }
	double y() const { return m_y; }
	double z() const { return m_z; }

	QString toDisplayString() const
	{
		return QStringLiteral("(%1, %2, %3)")
			.arg(m_x, 0, 'f', 3)
			.arg(m_y, 0, 'f', 3)
			.arg(m_z, 0, 'f', 3);
	}

private:
	double m_x = 0.0;
	double m_y = 0.0;
	double m_z = 0.0;
};

inline QString formatAnyNodeData(const std::shared_ptr<QtNodes::NodeData> &data)
{
	if (!data)
		return QStringLiteral("<null>");
	if (auto v = std::dynamic_pointer_cast<FloatData>(data))
		return v->toDisplayString();
	if (auto v = std::dynamic_pointer_cast<IntData>(data))
		return v->toDisplayString();
	if (auto v = std::dynamic_pointer_cast<BoolData>(data))
		return v->toDisplayString();
	if (auto v = std::dynamic_pointer_cast<StringData>(data))
		return v->value();
	if (auto v = std::dynamic_pointer_cast<Vec3Data>(data))
		return v->toDisplayString();
	return QStringLiteral("[%1]").arg(data->type().name);
}

} // namespace LogicGraph
