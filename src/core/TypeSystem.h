#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

#include <unordered_map>
#include <vector>

namespace LogicGraph::Core
{

using TypeId = QString;

struct TypeDescriptor
{
	TypeId id;
	QString displayName;
	QString csharpType;
	QString defaultCSharpLiteral;
	QString colorHex;
	TypeId parentTypeId;
	bool isExec = false;
	bool isWildcard = false;
	QString valueEditorKind;
	QStringList enumValues;
};

struct CoercionRule
{
	TypeId fromType;
	TypeId toType;
	QString csharpTemplate; // Uses {0} placeholder for the source expression
};

class TypeRegistry
{
public:
	void registerType(TypeDescriptor desc);
	void registerCoercion(CoercionRule rule);

	const TypeDescriptor *findType(const TypeId &id) const;
	std::vector<const TypeDescriptor *> allTypes() const;

	bool isSubtypeOf(const TypeId &derived, const TypeId &base) const;
	bool canConnect(const TypeId &outType, const TypeId &inType) const;

	QString formatCoercionCSharp(const TypeId &fromType, const TypeId &toType, const QString &expr) const;
	QString formatLiteralCSharp(const TypeId &typeId, const QJsonValue &value) const;

	QJsonObject saveToJson() const;
	bool loadFromJson(const QJsonObject &root, QString *errorOut = nullptr);

	static TypeRegistry createDefault();

private:
	const CoercionRule *findCoercion(const TypeId &fromType, const TypeId &toType) const;

	std::unordered_map<TypeId, TypeDescriptor> m_types;
	std::vector<TypeId> m_order;
	std::vector<CoercionRule> m_coercions;
};

} // namespace LogicGraph::Core
