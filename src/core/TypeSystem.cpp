#include "TypeSystem.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>

#include <cmath>
#include <utility>

namespace LogicGraph::Core
{

namespace
{

QString formatInvariantDouble(double v)
{
	if (!std::isfinite(v))
		return QStringLiteral("0.0");
	QString s = QLocale::c().toString(v, 'g', 15);
	if (!s.contains(QLatin1Char('.')) && !s.contains(QLatin1Char('e')) && !s.contains(QLatin1Char('E')))
		s += QStringLiteral(".0");
	return s;
}

QString formatInvariantFloat(double v)
{
	if (!std::isfinite(v))
		return QStringLiteral("0.0f");
	QString s = QLocale::c().toString(static_cast<float>(v), 'g', 7);
	if (!s.contains(QLatin1Char('.')) && !s.contains(QLatin1Char('e')) && !s.contains(QLatin1Char('E')))
		s += QStringLiteral(".0");
	return s + QLatin1Char('f');
}

QString escapeCSharpString(const QString &raw)
{
	QString out;
	out.reserve(raw.size() + 2);
	out += QLatin1Char('"');
	for (const QChar c : raw)
	{
		switch (c.unicode())
		{
		case '\\':
			out += QStringLiteral("\\\\");
			break;
		case '"':
			out += QStringLiteral("\\\"");
			break;
		case '\n':
			out += QStringLiteral("\\n");
			break;
		case '\r':
			out += QStringLiteral("\\r");
			break;
		case '\t':
			out += QStringLiteral("\\t");
			break;
		default:
			out += c;
			break;
		}
	}
	out += QLatin1Char('"');
	return out;
}

bool extractComponents(const QJsonValue &value, int count, std::vector<double> &out)
{
	out.assign(static_cast<size_t>(count), 0.0);
	if (value.isArray())
	{
		const QJsonArray arr = value.toArray();
		if (arr.isEmpty())
			return false;
		for (int i = 0; i < count && i < arr.size(); ++i)
			out[static_cast<size_t>(i)] = arr[i].toDouble(0.0);
		return true;
	}
	if (value.isObject())
	{
		const QJsonObject obj = value.toObject();
		static const char *keys[] = {"x", "y", "z", "w"};
		bool any = false;
		for (int i = 0; i < count; ++i)
		{
			const QString k = QString::fromLatin1(keys[i]);
			if (obj.contains(k))
			{
				out[static_cast<size_t>(i)] = obj.value(k).toDouble(0.0);
				any = true;
			}
		}
		return any;
	}
	return false;
}

} // namespace

void TypeRegistry::registerType(TypeDescriptor desc)
{
	if (desc.id.isEmpty())
		return;
	const auto [it, inserted] = m_types.emplace(desc.id, desc);
	if (inserted)
	{
		m_order.push_back(desc.id);
	}
	else
	{
		it->second = std::move(desc);
	}
}

void TypeRegistry::registerCoercion(CoercionRule rule)
{
	if (rule.fromType.isEmpty() || rule.toType.isEmpty() || rule.csharpTemplate.isEmpty())
		return;

	for (auto &existing : m_coercions)
	{
		if (existing.fromType == rule.fromType && existing.toType == rule.toType)
		{
			existing.csharpTemplate = std::move(rule.csharpTemplate);
			return;
		}
	}
	m_coercions.push_back(std::move(rule));
}

const TypeDescriptor *TypeRegistry::findType(const TypeId &id) const
{
	const auto it = m_types.find(id);
	return it != m_types.end() ? &it->second : nullptr;
}

std::vector<const TypeDescriptor *> TypeRegistry::allTypes() const
{
	std::vector<const TypeDescriptor *> result;
	result.reserve(m_order.size());
	for (const TypeId &id : m_order)
	{
		if (const auto *desc = findType(id))
			result.push_back(desc);
	}
	return result;
}

bool TypeRegistry::isSubtypeOf(const TypeId &derived, const TypeId &base) const
{
	if (derived.isEmpty() || base.isEmpty())
		return false;
	if (derived == base)
		return true;

	QSet<TypeId> visited;
	TypeId cur = derived;
	while (!cur.isEmpty() && !visited.contains(cur))
	{
		visited.insert(cur);
		const TypeDescriptor *desc = findType(cur);
		if (!desc || desc->parentTypeId.isEmpty())
			break;
		if (desc->parentTypeId == base)
			return true;
		cur = desc->parentTypeId;
	}
	return false;
}

const CoercionRule *TypeRegistry::findCoercion(const TypeId &fromType, const TypeId &toType) const
{
	for (const auto &rule : m_coercions)
	{
		if (rule.fromType == fromType && rule.toType == toType)
			return &rule;
	}
	return nullptr;
}

bool TypeRegistry::canConnect(const TypeId &outType, const TypeId &inType) const
{
	if (outType.isEmpty() || inType.isEmpty())
		return false;

	const TypeDescriptor *outDesc = findType(outType);
	const TypeDescriptor *inDesc = findType(inType);

	const bool outIsExec = outDesc ? outDesc->isExec : (outType == QStringLiteral("core.exec"));
	const bool inIsExec = inDesc ? inDesc->isExec : (inType == QStringLiteral("core.exec"));
	if (outIsExec || inIsExec)
		return outIsExec && inIsExec;

	if (outType == inType)
		return true;
	if ((outDesc && outDesc->isWildcard) || (inDesc && inDesc->isWildcard))
		return true;
	if (isSubtypeOf(outType, inType))
		return true;
	if (findCoercion(outType, inType) != nullptr)
		return true;

	return false;
}

QString TypeRegistry::formatCoercionCSharp(const TypeId &fromType, const TypeId &toType, const QString &expr) const
{
	if (fromType == toType || fromType.isEmpty() || toType.isEmpty())
		return expr;

	const TypeDescriptor *toDesc = findType(toType);
	if (toDesc && toDesc->isWildcard)
		return expr;
	if (isSubtypeOf(fromType, toType))
		return expr;

	if (const CoercionRule *rule = findCoercion(fromType, toType))
	{
		QString out = rule->csharpTemplate;
		out.replace(QStringLiteral("{0}"), expr);
		return out;
	}
	return expr;
}

QString TypeRegistry::formatLiteralCSharp(const TypeId &typeId, const QJsonValue &value) const
{
	const TypeDescriptor *desc = findType(typeId);
	const QString fallback = (desc && !desc->defaultCSharpLiteral.isEmpty())
		? desc->defaultCSharpLiteral
		: QStringLiteral("default");

	if (value.isNull() || value.isUndefined())
		return fallback;

	if (typeId == QStringLiteral("core.bool"))
	{
		if (value.isBool())
			return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
		if (value.isString())
			return value.toString().trimmed().compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0
				? QStringLiteral("true")
				: QStringLiteral("false");
		return value.toInt(0) != 0 ? QStringLiteral("true") : QStringLiteral("false");
	}

	if (typeId == QStringLiteral("core.int"))
	{
		if (value.isDouble())
			return QString::number(value.toInt(0));
		if (value.isString())
		{
			bool ok = false;
			const int v = value.toString().trimmed().toInt(&ok);
			return ok ? QString::number(v) : fallback;
		}
		return fallback;
	}

	if (typeId == QStringLiteral("core.float"))
	{
		if (value.isDouble())
			return formatInvariantFloat(value.toDouble(0.0));
		if (value.isString())
		{
			bool ok = false;
			const double v = QLocale::c().toDouble(value.toString().trimmed(), &ok);
			return ok ? formatInvariantFloat(v) : fallback;
		}
		return fallback;
	}

	if (typeId == QStringLiteral("core.double"))
	{
		if (value.isDouble())
			return formatInvariantDouble(value.toDouble(0.0));
		if (value.isString())
		{
			bool ok = false;
			const double v = QLocale::c().toDouble(value.toString().trimmed(), &ok);
			return ok ? formatInvariantDouble(v) : fallback;
		}
		return fallback;
	}

	if (typeId == QStringLiteral("core.string"))
	{
		if (value.isString())
			return escapeCSharpString(value.toString());
		if (value.isBool())
			return escapeCSharpString(value.toBool() ? QStringLiteral("true") : QStringLiteral("false"));
		if (value.isDouble())
			return escapeCSharpString(formatInvariantDouble(value.toDouble()));
		return fallback;
	}

	if (typeId == QStringLiteral("unigine.vec2"))
	{
		std::vector<double> c;
		if (extractComponents(value, 2, c))
			return QStringLiteral("new Vec2(%1, %2)")
				.arg(formatInvariantDouble(c[0]), formatInvariantDouble(c[1]));
		return fallback;
	}

	if (typeId == QStringLiteral("unigine.vec3"))
	{
		std::vector<double> c;
		if (extractComponents(value, 3, c))
			return QStringLiteral("new Vec3(%1, %2, %3)")
				.arg(formatInvariantDouble(c[0]), formatInvariantDouble(c[1]), formatInvariantDouble(c[2]));
		return fallback;
	}

	if (typeId == QStringLiteral("unigine.vec4"))
	{
		std::vector<double> c;
		if (extractComponents(value, 4, c))
			return QStringLiteral("new Vec4(%1, %2, %3, %4)")
				.arg(formatInvariantDouble(c[0]), formatInvariantDouble(c[1]), formatInvariantDouble(c[2]), formatInvariantDouble(c[3]));
		return fallback;
	}

	if (typeId == QStringLiteral("unigine.quat"))
	{
		std::vector<double> c;
		if (extractComponents(value, 4, c))
			return QStringLiteral("new quat(%1, %2, %3, %4)")
				.arg(formatInvariantFloat(c[0]), formatInvariantFloat(c[1]), formatInvariantFloat(c[2]), formatInvariantFloat(c[3]));
		return fallback;
	}

	if (typeId == QStringLiteral("unigine.input_key"))
	{
		QString keyName = value.toString().trimmed();
		if (keyName.startsWith(QStringLiteral("Input.KEY.")))
			keyName = keyName.mid(10);
		static const QRegularExpression validIdent(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
		if (validIdent.match(keyName).hasMatch())
			return QStringLiteral("Input.KEY.%1").arg(keyName);
		return fallback;
	}

	return fallback;
}

TypeRegistry TypeRegistry::createDefault()
{
	TypeRegistry reg;

	reg.registerType({
		QStringLiteral("core.exec"),
		QStringLiteral("Exec"),
		QString(),
		QString(),
		QStringLiteral("#FFFFFF"),
		{},
		true,
		false,
		QString()
	});

	reg.registerType({
		QStringLiteral("core.any"),
		QStringLiteral("Wildcard"),
		QStringLiteral("object"),
		QStringLiteral("null"),
		QStringLiteral("#9AA4B4"),
		{},
		false,
		true,
		QString()
	});

	reg.registerType({
		QStringLiteral("core.bool"),
		QStringLiteral("Bool"),
		QStringLiteral("bool"),
		QStringLiteral("false"),
		QStringLiteral("#D93838"),
		{},
		false,
		false,
		QStringLiteral("checkbox")
	});

	reg.registerType({
		QStringLiteral("core.int"),
		QStringLiteral("Int"),
		QStringLiteral("int"),
		QStringLiteral("0"),
		QStringLiteral("#2ED9A6"),
		{},
		false,
		false,
		QStringLiteral("int")
	});

	reg.registerType({
		QStringLiteral("core.float"),
		QStringLiteral("Float"),
		QStringLiteral("float"),
		QStringLiteral("0.0f"),
		QStringLiteral("#7ED321"),
		{},
		false,
		false,
		QStringLiteral("float")
	});

	reg.registerType({
		QStringLiteral("core.double"),
		QStringLiteral("Double"),
		QStringLiteral("double"),
		QStringLiteral("0.0"),
		QStringLiteral("#56C442"),
		{},
		false,
		false,
		QStringLiteral("double")
	});

	reg.registerType({
		QStringLiteral("core.string"),
		QStringLiteral("String"),
		QStringLiteral("string"),
		QStringLiteral("\"\""),
		QStringLiteral("#F05AC8"),
		{},
		false,
		false,
		QStringLiteral("text")
	});

	reg.registerType({
		QStringLiteral("unigine.vec2"),
		QStringLiteral("Vec2"),
		QStringLiteral("Vec2"),
		QStringLiteral("Vec2.ZERO"),
		QStringLiteral("#F5D042"),
		{},
		false,
		false,
		QStringLiteral("vec2")
	});

	reg.registerType({
		QStringLiteral("unigine.vec3"),
		QStringLiteral("Vec3"),
		QStringLiteral("Vec3"),
		QStringLiteral("Vec3.ZERO"),
		QStringLiteral("#F5C428"),
		{},
		false,
		false,
		QStringLiteral("vec3")
	});

	reg.registerType({
		QStringLiteral("unigine.vec4"),
		QStringLiteral("Vec4"),
		QStringLiteral("Vec4"),
		QStringLiteral("Vec4.ZERO"),
		QStringLiteral("#E8AA20"),
		{},
		false,
		false,
		QStringLiteral("vec4")
	});

	reg.registerType({
		QStringLiteral("unigine.quat"),
		QStringLiteral("Quat"),
		QStringLiteral("quat"),
		QStringLiteral("quat.IDENTITY"),
		QStringLiteral("#9B8CE8"),
		{},
		false,
		false,
		QStringLiteral("quat")
	});

	reg.registerType({
		QStringLiteral("unigine.node"),
		QStringLiteral("Node"),
		QStringLiteral("Node"),
		QStringLiteral("null"),
		QStringLiteral("#3B9EFF"),
		{},
		false,
		false,
		QString()
	});

	reg.registerType({
		QStringLiteral("unigine.object"),
		QStringLiteral("Object"),
		QStringLiteral("Unigine.Object"),
		QStringLiteral("null"),
		QStringLiteral("#4FAFFF"),
		QStringLiteral("unigine.node"),
		false,
		false,
		QString()
	});

	reg.registerType({
		QStringLiteral("unigine.component"),
		QStringLiteral("Component"),
		QStringLiteral("Component"),
		QStringLiteral("null"),
		QStringLiteral("#56C2F0"),
		{},
		false,
		false,
		QString()
	});

	reg.registerType({
		QStringLiteral("unigine.input_key"),
		QStringLiteral("Input Key"),
		QStringLiteral("Input.KEY"),
		QStringLiteral("Input.KEY.SPACE"),
		QStringLiteral("#84A2E8"),
		{},
		false,
		false,
		QStringLiteral("enum")
	});

	// Standard automatic coercions
	reg.registerCoercion({QStringLiteral("core.int"), QStringLiteral("core.float"), QStringLiteral("(float)({0})")});
	reg.registerCoercion({QStringLiteral("core.int"), QStringLiteral("core.double"), QStringLiteral("(double)({0})")});
	reg.registerCoercion({QStringLiteral("core.float"), QStringLiteral("core.double"), QStringLiteral("(double)({0})")});
	reg.registerCoercion({QStringLiteral("core.double"), QStringLiteral("core.float"), QStringLiteral("(float)({0})")});

	reg.registerCoercion({
		QStringLiteral("core.int"),
		QStringLiteral("core.string"),
		QStringLiteral("({0}).ToString(System.Globalization.CultureInfo.InvariantCulture)")
	});
	reg.registerCoercion({
		QStringLiteral("core.float"),
		QStringLiteral("core.string"),
		QStringLiteral("({0}).ToString(System.Globalization.CultureInfo.InvariantCulture)")
	});
	reg.registerCoercion({
		QStringLiteral("core.double"),
		QStringLiteral("core.string"),
		QStringLiteral("({0}).ToString(System.Globalization.CultureInfo.InvariantCulture)")
	});
	reg.registerCoercion({
		QStringLiteral("core.bool"),
		QStringLiteral("core.string"),
		QStringLiteral("({0}).ToString()")
	});
	reg.registerCoercion({
		QStringLiteral("unigine.vec3"),
		QStringLiteral("core.string"),
		QStringLiteral("({0}).ToString()")
	});

	return reg;
}

} // namespace LogicGraph::Core
