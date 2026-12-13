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

bool TypeRegistry::isValidType(const TypeId &id) const
{
	if (isArrayTypeId(id))
	{
		const TypeId elem = arrayElementTypeId(id);
		if (isArrayTypeId(elem))
			return false;
		const TypeDescriptor *td = findType(elem);
		return td != nullptr && !td->isExec;
	}
	return findType(id) != nullptr;
}

bool TypeRegistry::isWildcardType(const TypeId &id) const
{
	if (id == QStringLiteral("core.any") || id == QStringLiteral("core.wildcard"))
		return true;
	if (isArrayTypeId(id))
		return isWildcardType(arrayElementTypeId(id));
	const TypeDescriptor *td = findType(id);
	return td != nullptr && td->isWildcard;
}

bool TypeRegistry::isReferenceType(const TypeId &id) const
{
	if (isArrayTypeId(id))
		return false;
	const TypeDescriptor *td = findType(id);
	return td != nullptr &&
		!td->isExec &&
		!td->isWildcard &&
		td->defaultCSharpLiteral == QStringLiteral("null");
}

QString TypeRegistry::displayNameForType(const TypeId &id) const
{
	if (isArrayTypeId(id))
	{
		const TypeId elem = arrayElementTypeId(id);
		if (isWildcardType(elem))
			return QStringLiteral("Array");
		return QStringLiteral("%1[]").arg(displayNameForType(elem));
	}
	const TypeDescriptor *td = findType(id);
	return td ? td->displayName : id;
}

QString TypeRegistry::csharpTypeFor(const TypeId &id) const
{
	if (isArrayTypeId(id))
		return QStringLiteral("List<%1>").arg(csharpTypeFor(arrayElementTypeId(id)));
	const TypeDescriptor *td = findType(id);
	return (td && !td->csharpType.isEmpty()) ? td->csharpType : QStringLiteral("object");
}

QString TypeRegistry::colorHexForType(const TypeId &id) const
{
	if (isArrayTypeId(id))
		return colorHexForType(arrayElementTypeId(id));
	const TypeDescriptor *td = findType(id);
	return (td && !td->colorHex.isEmpty()) ? td->colorHex : QStringLiteral("#9AA4B4");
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

	auto isScalarWildcard = [&](const TypeId &t, const TypeDescriptor *td) -> bool {
		if (isArrayTypeId(t))
			return false;
		return t == QStringLiteral("core.any") ||
			t == QStringLiteral("core.wildcard") ||
			(td && td->isWildcard);
	};

	const bool outIsArr = isArrayTypeId(outType);
	const bool inIsArr = isArrayTypeId(inType);
	if (outIsArr && inIsArr)
	{
		const TypeId outElem = arrayElementTypeId(outType);
		const TypeId inElem = arrayElementTypeId(inType);
		// C# List<T> is invariant: require exact element match or array wildcard
		return outElem == inElem || isWildcardType(outElem) || isWildcardType(inElem);
	}
	if (outIsArr != inIsArr)
	{
		return (!outIsArr && isScalarWildcard(outType, outDesc)) ||
			(!inIsArr && isScalarWildcard(inType, inDesc));
	}

	if (outType == inType)
		return true;
	if (isScalarWildcard(outType, outDesc) || isScalarWildcard(inType, inDesc))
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
	if (isArrayTypeId(fromType) || isArrayTypeId(toType))
		return expr;
	if (isWildcardType(toType))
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
	if (isArrayTypeId(typeId))
	{
		const TypeId elemId = arrayElementTypeId(typeId);
		const QString elemCs = csharpTypeFor(elemId);
		if (!value.isArray() || value.toArray().isEmpty())
			return QStringLiteral("new List<%1>()").arg(elemCs);
		QStringList items;
		const QJsonArray arr = value.toArray();
		items.reserve(arr.size());
		for (const QJsonValue &ev : arr)
			items << formatLiteralCSharp(elemId, ev);
		return QStringLiteral("new List<%1> { %2 }").arg(elemCs, items.join(QStringLiteral(", ")));
	}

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

	if (typeId == QStringLiteral("unigine.fvec2"))
	{
		std::vector<double> c;
		if (extractComponents(value, 2, c))
			return QStringLiteral("new vec2(%1, %2)")
				.arg(formatInvariantFloat(c[0]), formatInvariantFloat(c[1]));
		return fallback;
	}

	if (typeId == QStringLiteral("unigine.fvec3"))
	{
		std::vector<double> c;
		if (extractComponents(value, 3, c))
			return QStringLiteral("new vec3(%1, %2, %3)")
				.arg(formatInvariantFloat(c[0]), formatInvariantFloat(c[1]), formatInvariantFloat(c[2]));
		return fallback;
	}

	if (typeId == QStringLiteral("unigine.fvec4"))
	{
		std::vector<double> c;
		if (extractComponents(value, 4, c))
			return QStringLiteral("new vec4(%1, %2, %3, %4)")
				.arg(formatInvariantFloat(c[0]), formatInvariantFloat(c[1]), formatInvariantFloat(c[2]), formatInvariantFloat(c[3]));
		return fallback;
	}

	if (typeId == QStringLiteral("unigine.ivec2"))
	{
		std::vector<double> c;
		if (extractComponents(value, 2, c))
			return QStringLiteral("new ivec2(%1, %2)")
				.arg(QString::number(static_cast<int>(std::llround(c[0]))), QString::number(static_cast<int>(std::llround(c[1]))));
		return fallback;
	}

	if (typeId == QStringLiteral("unigine.ivec3"))
	{
		std::vector<double> c;
		if (extractComponents(value, 3, c))
			return QStringLiteral("new ivec3(%1, %2, %3)")
				.arg(QString::number(static_cast<int>(std::llround(c[0]))), QString::number(static_cast<int>(std::llround(c[1]))), QString::number(static_cast<int>(std::llround(c[2]))));
		return fallback;
	}

	if (desc && desc->valueEditorKind == QStringLiteral("enum") && !desc->csharpType.isEmpty())
	{
		QString enumMember = value.toString().trimmed();
		const QString prefix = desc->csharpType + QLatin1Char('.');
		if (enumMember.startsWith(prefix))
			enumMember = enumMember.mid(prefix.size());
		static const QRegularExpression validIdent(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
		if (validIdent.match(enumMember).hasMatch())
			return prefix + enumMember;
		return fallback;
	}

	return fallback;
}

QJsonObject TypeRegistry::saveToJson() const
{
	QJsonArray typesArr;
	for (const TypeId &id : m_order)
	{
		const TypeDescriptor *td = findType(id);
		if (!td)
			continue;

		QJsonObject obj;
		obj[QStringLiteral("id")] = td->id;
		obj[QStringLiteral("displayName")] = td->displayName;
		if (!td->csharpType.isEmpty())
			obj[QStringLiteral("csharpType")] = td->csharpType;
		if (!td->defaultCSharpLiteral.isEmpty())
			obj[QStringLiteral("defaultCSharpLiteral")] = td->defaultCSharpLiteral;
		if (!td->colorHex.isEmpty())
			obj[QStringLiteral("colorHex")] = td->colorHex;
		if (!td->parentTypeId.isEmpty())
			obj[QStringLiteral("parentTypeId")] = td->parentTypeId;
		if (td->isExec)
			obj[QStringLiteral("isExec")] = true;
		if (td->isWildcard)
			obj[QStringLiteral("isWildcard")] = true;
		if (!td->valueEditorKind.isEmpty())
			obj[QStringLiteral("valueEditorKind")] = td->valueEditorKind;
		if (!td->enumValues.isEmpty())
			obj[QStringLiteral("enumValues")] = QJsonArray::fromStringList(td->enumValues);
		typesArr.append(obj);
	}

	QJsonArray coercionsArr;
	for (const CoercionRule &rule : m_coercions)
	{
		QJsonObject obj;
		obj[QStringLiteral("fromType")] = rule.fromType;
		obj[QStringLiteral("toType")] = rule.toType;
		obj[QStringLiteral("csharpTemplate")] = rule.csharpTemplate;
		coercionsArr.append(obj);
	}

	QJsonObject root;
	root[QStringLiteral("schemaVersion")] = 1;
	root[QStringLiteral("types")] = typesArr;
	root[QStringLiteral("coercions")] = coercionsArr;
	return root;
}

bool TypeRegistry::loadFromJson(const QJsonObject &root, QString *errorOut)
{
	if (root.contains(QStringLiteral("types")))
	{
		if (!root.value(QStringLiteral("types")).isArray())
		{
			if (errorOut)
				*errorOut = QStringLiteral("'types' must be an array");
			return false;
		}
		const QJsonArray arr = root.value(QStringLiteral("types")).toArray();
		for (const QJsonValue &v : arr)
		{
			const QJsonObject obj = v.toObject();
			TypeDescriptor td;
			td.id = obj.value(QStringLiteral("id")).toString();
			if (td.id.isEmpty())
			{
				if (errorOut)
					*errorOut = QStringLiteral("Type descriptor missing 'id'");
				return false;
			}
			td.displayName = obj.value(QStringLiteral("displayName")).toString(td.id);
			td.csharpType = obj.value(QStringLiteral("csharpType")).toString();
			td.defaultCSharpLiteral = obj.value(QStringLiteral("defaultCSharpLiteral")).toString();
			td.colorHex = obj.value(QStringLiteral("colorHex")).toString(QStringLiteral("#9AA4B4"));
			td.parentTypeId = obj.value(QStringLiteral("parentTypeId")).toString();
			td.isExec = obj.value(QStringLiteral("isExec")).toBool(false);
			td.isWildcard = obj.value(QStringLiteral("isWildcard")).toBool(false);
			td.valueEditorKind = obj.value(QStringLiteral("valueEditorKind")).toString();
			const QJsonArray enumArr = obj.value(QStringLiteral("enumValues")).toArray();
			for (const QJsonValue &ev : enumArr)
			{
				const QString s = ev.toString().trimmed();
				if (!s.isEmpty())
					td.enumValues.push_back(s);
			}
			registerType(std::move(td));
		}
	}

	if (root.contains(QStringLiteral("coercions")))
	{
		if (!root.value(QStringLiteral("coercions")).isArray())
		{
			if (errorOut)
				*errorOut = QStringLiteral("'coercions' must be an array");
			return false;
		}
		const QJsonArray arr = root.value(QStringLiteral("coercions")).toArray();
		for (const QJsonValue &v : arr)
		{
			const QJsonObject obj = v.toObject();
			CoercionRule rule;
			rule.fromType = obj.value(QStringLiteral("fromType")).toString();
			rule.toType = obj.value(QStringLiteral("toType")).toString();
			rule.csharpTemplate = obj.value(QStringLiteral("csharpTemplate")).toString();
			if (!rule.fromType.isEmpty() && !rule.toType.isEmpty() && !rule.csharpTemplate.isEmpty())
				registerCoercion(std::move(rule));
		}
	}

	return true;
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
		QStringLiteral("enum"),
		{
			QStringLiteral("SPACE"), QStringLiteral("W"), QStringLiteral("A"), QStringLiteral("S"), QStringLiteral("D"),
			QStringLiteral("E"), QStringLiteral("R"), QStringLiteral("F"), QStringLiteral("Q"),
			QStringLiteral("ESC"), QStringLiteral("RETURN"), QStringLiteral("TAB"), QStringLiteral("BACKSPACE"),
			QStringLiteral("ANY_SHIFT"), QStringLiteral("ANY_CTRL"), QStringLiteral("ANY_ALT"),
			QStringLiteral("UP"), QStringLiteral("DOWN"), QStringLiteral("LEFT"), QStringLiteral("RIGHT"),
			QStringLiteral("DIGIT_0"), QStringLiteral("DIGIT_1"), QStringLiteral("DIGIT_2"), QStringLiteral("DIGIT_3"),
			QStringLiteral("DIGIT_4"), QStringLiteral("DIGIT_5"), QStringLiteral("DIGIT_6"), QStringLiteral("DIGIT_7"),
			QStringLiteral("DIGIT_8"), QStringLiteral("DIGIT_9"),
			QStringLiteral("F1"), QStringLiteral("F2"), QStringLiteral("F3"), QStringLiteral("F4"),
			QStringLiteral("F5"), QStringLiteral("F6"), QStringLiteral("F7"), QStringLiteral("F8"),
			QStringLiteral("F9"), QStringLiteral("F10"), QStringLiteral("F11"), QStringLiteral("F12")
		}
	});

	reg.registerType({
		QStringLiteral("unigine.fvec2"),
		QStringLiteral("vec2"),
		QStringLiteral("vec2"),
		QStringLiteral("vec2.ZERO"),
		QStringLiteral("#F5D042"),
		{},
		false,
		false,
		QStringLiteral("vec2")
	});

	reg.registerType({
		QStringLiteral("unigine.fvec3"),
		QStringLiteral("vec3"),
		QStringLiteral("vec3"),
		QStringLiteral("vec3.ZERO"),
		QStringLiteral("#F5C428"),
		{},
		false,
		false,
		QStringLiteral("vec3")
	});

	reg.registerType({
		QStringLiteral("unigine.fvec4"),
		QStringLiteral("vec4"),
		QStringLiteral("vec4"),
		QStringLiteral("vec4.ZERO"),
		QStringLiteral("#E8AA20"),
		{},
		false,
		false,
		QStringLiteral("vec4")
	});

	reg.registerType({
		QStringLiteral("unigine.ivec2"),
		QStringLiteral("ivec2"),
		QStringLiteral("ivec2"),
		QStringLiteral("ivec2.ZERO"),
		QStringLiteral("#42D9B8"),
		{},
		false,
		false,
		QString()
	});

	reg.registerType({
		QStringLiteral("unigine.ivec3"),
		QStringLiteral("ivec3"),
		QStringLiteral("ivec3"),
		QStringLiteral("ivec3.ZERO"),
		QStringLiteral("#42D9B8"),
		{},
		false,
		false,
		QString()
	});

	// Standard automatic coercions
	reg.registerCoercion({QStringLiteral("core.int"), QStringLiteral("core.float"), QStringLiteral("(float)({0})")});
	reg.registerCoercion({QStringLiteral("core.int"), QStringLiteral("core.double"), QStringLiteral("(double)({0})")});
	reg.registerCoercion({QStringLiteral("core.float"), QStringLiteral("core.double"), QStringLiteral("(double)({0})")});
	reg.registerCoercion({QStringLiteral("core.double"), QStringLiteral("core.float"), QStringLiteral("(float)({0})")});
	reg.registerCoercion({QStringLiteral("unigine.vec2"), QStringLiteral("unigine.fvec2"), QStringLiteral("new vec2({0})")});
	reg.registerCoercion({QStringLiteral("unigine.fvec2"), QStringLiteral("unigine.vec2"), QStringLiteral("new Vec2({0})")});
	reg.registerCoercion({QStringLiteral("unigine.vec3"), QStringLiteral("unigine.fvec3"), QStringLiteral("new vec3({0})")});
	reg.registerCoercion({QStringLiteral("unigine.fvec3"), QStringLiteral("unigine.vec3"), QStringLiteral("new Vec3({0})")});
	reg.registerCoercion({QStringLiteral("unigine.vec4"), QStringLiteral("unigine.fvec4"), QStringLiteral("new vec4({0})")});
	reg.registerCoercion({QStringLiteral("unigine.fvec4"), QStringLiteral("unigine.vec4"), QStringLiteral("new Vec4({0})")});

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
	reg.registerCoercion({
		QStringLiteral("unigine.fvec3"),
		QStringLiteral("core.string"),
		QStringLiteral("({0}).ToString()")
	});

	return reg;
}

} // namespace LogicGraph::Core
