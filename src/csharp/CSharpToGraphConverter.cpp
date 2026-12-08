#include "CSharpToGraphConverter.h"

#include "../nodes/ScriptFlowNodes.h"

#include <QtNodes/Definitions>

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>

#include <algorithm>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace LogicGraph
{

namespace
{

// ---- Lightweight C# Source Preprocessor ----

QString stripCommentsAndDirectives(const QString &src)
{
	QString out;
	out.reserve(src.size());

	const int n = src.size();
	bool inString = false;
	bool inVerbatimString = false;
	bool inChar = false;
	bool inLineComment = false;
	bool inBlockComment = false;
	bool atLineStart = true;

	for (int i = 0; i < n; ++i)
	{
		const QChar c = src[i];
		const QChar next = (i + 1 < n) ? src[i + 1] : QChar();

		if (inLineComment)
		{
			if (c == QLatin1Char('\n'))
			{
				inLineComment = false;
				atLineStart = true;
				out.append(c);
			}
			continue;
		}
		if (inBlockComment)
		{
			if (c == QLatin1Char('*') && next == QLatin1Char('/'))
			{
				inBlockComment = false;
				++i;
			}
			else if (c == QLatin1Char('\n'))
			{
				out.append(c);
			}
			continue;
		}
		if (inVerbatimString)
		{
			out.append(c);
			if (c == QLatin1Char('"'))
			{
				if (next == QLatin1Char('"'))
				{
					out.append(next);
					++i;
				}
				else
				{
					inVerbatimString = false;
				}
			}
			continue;
		}
		if (inString)
		{
			out.append(c);
			if (c == QLatin1Char('\\') && i + 1 < n)
			{
				out.append(next);
				++i;
			}
			else if (c == QLatin1Char('"'))
			{
				inString = false;
			}
			continue;
		}
		if (inChar)
		{
			out.append(c);
			if (c == QLatin1Char('\\') && i + 1 < n)
			{
				out.append(next);
				++i;
			}
			else if (c == QLatin1Char('\''))
			{
				inChar = false;
			}
			continue;
		}

		if (atLineStart && c == QLatin1Char('#'))
		{
			inLineComment = true;
			continue;
		}
		if (c == QLatin1Char('/') && next == QLatin1Char('/'))
		{
			inLineComment = true;
			++i;
			continue;
		}
		if (c == QLatin1Char('/') && next == QLatin1Char('*'))
		{
			inBlockComment = true;
			++i;
			continue;
		}
		if (c == QLatin1Char('@') && next == QLatin1Char('"'))
		{
			inVerbatimString = true;
			out.append(c);
			out.append(next);
			++i;
			atLineStart = false;
			continue;
		}
		if (c == QLatin1Char('"'))
		{
			inString = true;
			out.append(c);
			atLineStart = false;
			continue;
		}
		if (c == QLatin1Char('\''))
		{
			inChar = true;
			out.append(c);
			atLineStart = false;
			continue;
		}

		if (c == QLatin1Char('\n'))
			atLineStart = true;
		else if (!c.isSpace())
			atLineStart = false;

		out.append(c);
	}

	return out;
}

int findMatchingDelimiter(const QString &s, int openPos, QChar openCh, QChar closeCh)
{
	int depth = 0;
	bool inStr = false;
	bool inChr = false;
	for (int i = openPos; i < s.size(); ++i)
	{
		const QChar c = s[i];
		if (inStr)
		{
			if (c == QLatin1Char('\\'))
				++i;
			else if (c == QLatin1Char('"'))
				inStr = false;
			continue;
		}
		if (inChr)
		{
			if (c == QLatin1Char('\\'))
				++i;
			else if (c == QLatin1Char('\''))
				inChr = false;
			continue;
		}
		if (c == QLatin1Char('"'))
		{
			inStr = true;
			continue;
		}
		if (c == QLatin1Char('\''))
		{
			inChr = true;
			continue;
		}
		if (c == openCh)
			++depth;
		else if (c == closeCh)
		{
			--depth;
			if (depth == 0)
				return i;
		}
	}
	return -1;
}

void skipWhitespace(const QString &s, int &pos)
{
	while (pos < s.size() && s[pos].isSpace())
		++pos;
}

bool matchKeywordAt(const QString &s, int pos, const QString &kw)
{
	if (s.mid(pos, kw.size()).compare(kw, Qt::CaseSensitive) != 0)
		return false;
	const int after = pos + kw.size();
	if (after < s.size() && (s[after].isLetterOrNumber() || s[after] == QLatin1Char('_')))
		return false;
	return true;
}

// ---- Lightweight AST for Method Statements ----

struct StmtNode
{
	enum class Kind
	{
		Statement,
		If,
		Loop,
		Return
	};

	Kind kind = Kind::Statement;
	QString header;     // condition / loop header / return expr / raw code
	QString loopKind;   // for / while / foreach
	std::vector<std::unique_ptr<StmtNode>> branchA; // then / loop body
	std::vector<std::unique_ptr<StmtNode>> branchB; // else
};

QString normalizeSpaces(const QString &raw)
{
	static const QRegularExpression wsRe(QStringLiteral("\\s+"));
	return raw.trimmed().replace(wsRe, QStringLiteral(" "));
}

std::vector<std::unique_ptr<StmtNode>> parseBlock(const QString &code, int start, int end, int depth = 0);

std::vector<std::unique_ptr<StmtNode>> parseSingleOrBlock(const QString &code, int &pos, int end, int depth)
{
	skipWhitespace(code, pos);
	if (pos >= end)
		return {};

	if (code[pos] == QLatin1Char('{'))
	{
		const int closeBrace = findMatchingDelimiter(code, pos, QLatin1Char('{'), QLatin1Char('}'));
		if (closeBrace < 0 || closeBrace >= end)
		{
			pos = end;
			return {};
		}
		auto stmts = parseBlock(code, pos + 1, closeBrace, depth + 1);
		pos = closeBrace + 1;
		return stmts;
	}

	// Single statement until ';'
	int semi = pos;
	bool inStr = false;
	bool inChr = false;
	while (semi < end)
	{
		const QChar c = code[semi];
		if (inStr)
		{
			if (c == QLatin1Char('\\'))
				++semi;
			else if (c == QLatin1Char('"'))
				inStr = false;
		}
		else if (inChr)
		{
			if (c == QLatin1Char('\\'))
				++semi;
			else if (c == QLatin1Char('\''))
				inChr = false;
		}
		else if (c == QLatin1Char('"'))
		{
			inStr = true;
		}
		else if (c == QLatin1Char('\''))
		{
			inChr = true;
		}
		else if (c == QLatin1Char(';'))
		{
			break;
		}
		++semi;
	}

	auto stmts = parseBlock(code, pos, std::min(semi + 1, end), depth + 1);
	pos = std::min(semi + 1, end);
	return stmts;
}

std::vector<std::unique_ptr<StmtNode>> parseBlock(const QString &code, int start, int end, int depth)
{
	std::vector<std::unique_ptr<StmtNode>> result;
	if (depth > 4)
		return result;

	int pos = start;
	constexpr int kMaxStatementsPerBlock = 14;

	while (pos < end && static_cast<int>(result.size()) < kMaxStatementsPerBlock)
	{
		skipWhitespace(code, pos);
		if (pos >= end)
			break;

		if (code[pos] == QLatin1Char(';'))
		{
			++pos;
			continue;
		}

		// Nested bare block { ... }
		if (code[pos] == QLatin1Char('{'))
		{
			const int closeB = findMatchingDelimiter(code, pos, QLatin1Char('{'), QLatin1Char('}'));
			if (closeB < 0 || closeB >= end)
				break;
			auto nested = parseBlock(code, pos + 1, closeB, depth + 1);
			for (auto &n : nested)
				result.push_back(std::move(n));
			pos = closeB + 1;
			continue;
		}

		// if (...) ... [else ...]
		if (matchKeywordAt(code, pos, QStringLiteral("if")))
		{
			pos += 2;
			skipWhitespace(code, pos);
			if (pos < end && code[pos] == QLatin1Char('('))
			{
				const int closeP = findMatchingDelimiter(code, pos, QLatin1Char('('), QLatin1Char(')'));
				if (closeP > pos && closeP < end)
				{
					auto node = std::make_unique<StmtNode>();
					node->kind = StmtNode::Kind::If;
					node->header = normalizeSpaces(code.mid(pos + 1, closeP - pos - 1));
					pos = closeP + 1;
					node->branchA = parseSingleOrBlock(code, pos, end, depth);

					int look = pos;
					skipWhitespace(code, look);
					if (look < end && matchKeywordAt(code, look, QStringLiteral("else")))
					{
						pos = look + 4;
						node->branchB = parseSingleOrBlock(code, pos, end, depth);
					}
					result.push_back(std::move(node));
					continue;
				}
			}
		}

		// for / while / foreach
		QString loopKw;
		if (matchKeywordAt(code, pos, QStringLiteral("foreach")))
			loopKw = QStringLiteral("foreach");
		else if (matchKeywordAt(code, pos, QStringLiteral("for")))
			loopKw = QStringLiteral("for");
		else if (matchKeywordAt(code, pos, QStringLiteral("while")))
			loopKw = QStringLiteral("while");

		if (!loopKw.isEmpty())
		{
			pos += loopKw.size();
			skipWhitespace(code, pos);
			if (pos < end && code[pos] == QLatin1Char('('))
			{
				const int closeP = findMatchingDelimiter(code, pos, QLatin1Char('('), QLatin1Char(')'));
				if (closeP > pos && closeP < end)
				{
					auto node = std::make_unique<StmtNode>();
					node->kind = StmtNode::Kind::Loop;
					node->loopKind = loopKw;
					node->header = normalizeSpaces(code.mid(pos + 1, closeP - pos - 1));
					pos = closeP + 1;
					node->branchA = parseSingleOrBlock(code, pos, end, depth);
					result.push_back(std::move(node));
					continue;
				}
			}
		}

		// return ...;
		if (matchKeywordAt(code, pos, QStringLiteral("return")))
		{
			pos += 6;
			int semi = code.indexOf(QLatin1Char(';'), pos);
			if (semi < 0 || semi >= end)
				semi = end;
			auto node = std::make_unique<StmtNode>();
			node->kind = StmtNode::Kind::Return;
			node->header = normalizeSpaces(code.mid(pos, semi - pos));
			pos = std::min(semi + 1, end);
			result.push_back(std::move(node));
			continue;
		}

		// Generic statement until ';' (skipping nested braces like lambdas/switch/initializers)
		const int stmtStart = pos;
		bool inStr = false;
		bool inChr = false;
		int braceDepth = 0;
		while (pos < end)
		{
			const QChar c = code[pos];
			if (inStr)
			{
				if (c == QLatin1Char('\\'))
					++pos;
				else if (c == QLatin1Char('"'))
					inStr = false;
			}
			else if (inChr)
			{
				if (c == QLatin1Char('\\'))
					++pos;
				else if (c == QLatin1Char('\''))
					inChr = false;
			}
			else if (c == QLatin1Char('"'))
			{
				inStr = true;
			}
			else if (c == QLatin1Char('\''))
			{
				inChr = true;
			}
			else if (c == QLatin1Char('{'))
			{
				++braceDepth;
			}
			else if (c == QLatin1Char('}'))
			{
				if (braceDepth > 0)
				{
					--braceDepth;
					if (braceDepth == 0)
					{
						++pos;
						break;
					}
				}
			}
			else if (c == QLatin1Char(';') && braceDepth == 0)
			{
				++pos;
				break;
			}
			++pos;
		}

		QString stmtText = normalizeSpaces(code.mid(stmtStart, pos - stmtStart));
		if (stmtText.endsWith(QLatin1Char(';')))
			stmtText.chop(1);
		stmtText = stmtText.trimmed();

		if (!stmtText.isEmpty())
		{
			auto node = std::make_unique<StmtNode>();
			node->kind = StmtNode::Kind::Statement;
			node->header = stmtText;
			result.push_back(std::move(node));
		}
	}

	return result;
}

QString classifyStatementTitle(const QString &code)
{
	static const QRegularExpression callRe(QStringLiteral(R"(^([A-Za-z_][A-Za-z0-9_.]*)\s*\()"));
	if (auto m = callRe.match(code); m.hasMatch())
		return QStringLiteral("Call: %1").arg(m.captured(1));

	static const QRegularExpression assignRe(QStringLiteral(R"(^([A-Za-z_][A-Za-z0-9_.]*)\s*(?:\+|-|\*|/)?=(?!=))"));
	if (auto m = assignRe.match(code); m.hasMatch())
		return QStringLiteral("Set: %1").arg(m.captured(1));

	static const QRegularExpression declRe(QStringLiteral(R"(^(?:var|[A-Za-z_][A-Za-z0-9_.<>]*)\s+([A-Za-z_][A-Za-z0-9_]*)\s*=)"));
	if (auto m = declRe.match(code); m.hasMatch())
		return QStringLiteral("Local: %1").arg(m.captured(1));

	return QStringLiteral("C# Action");
}

struct ParsedField
{
	QString csType;
	QString name;
	QString initValue;
	bool showInEditor = false;
};

struct ParsedMethod
{
	QString name;
	QString params;
	QString body;
	int priority = 10;
};

struct GraphLayoutBuilder
{
	QtNodes::DataFlowGraphModel &model;
	CSharpConversionResult &stats;
	std::unordered_map<QString, QtNodes::NodeId> variableNodes;

	static constexpr double kStepX = 320.0;
	static constexpr double kBranchGapY = 175.0;

	void wire(QtNodes::NodeId outId, QtNodes::PortIndex outPort, QtNodes::NodeId inId, QtNodes::PortIndex inPort)
	{
		model.addConnection(QtNodes::ConnectionId{outId, outPort, inId, inPort});
		stats.connectionsCreated++;
	}

	void tryConnectReferencedVariable(QtNodes::NodeId stmtNodeId, const QString &codeText)
	{
		for (const auto &[varName, varNodeId] : variableNodes)
		{
			const QRegularExpression wordRe(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(varName)));
			if (wordRe.match(codeText).hasMatch())
			{
				wire(varNodeId, 0, stmtNodeId, 1);
				return; // One ref wire per statement keeps the graph clean
			}
		}
	}

	// Returns total vertical height consumed by this chain
	double emitChain(
		const std::vector<std::unique_ptr<StmtNode>> &stmts,
		QtNodes::NodeId prevNodeId,
		QtNodes::PortIndex prevOutPort,
		double startX,
		double startY)
	{
		double curX = startX;
		double maxBottomY = startY + 130.0;

		QtNodes::NodeId currentPrev = prevNodeId;
		QtNodes::PortIndex currentPrevPort = prevOutPort;

		for (const auto &stmt : stmts)
		{
			if (!stmt)
				continue;

			if (stmt->kind == StmtNode::Kind::Statement)
			{
				const QtNodes::NodeId id = model.addNode(StatementNodeModel::Name());
				stats.nodesCreated++;
				model.setNodeData(id, QtNodes::NodeRole::Position, QPointF(curX, startY));
				if (auto *m = model.delegateModel<StatementNodeModel>(id))
				{
					m->setStatement(classifyStatementTitle(stmt->header), stmt->header);
				}
				wire(currentPrev, currentPrevPort, id, 0);
				tryConnectReferencedVariable(id, stmt->header);

				currentPrev = id;
				currentPrevPort = 0;
				curX += kStepX;
			}
			else if (stmt->kind == StmtNode::Kind::Return)
			{
				const QtNodes::NodeId id = model.addNode(ReturnNodeModel::Name());
				stats.nodesCreated++;
				model.setNodeData(id, QtNodes::NodeRole::Position, QPointF(curX, startY));
				if (auto *m = model.delegateModel<ReturnNodeModel>(id))
				{
					m->setReturnExpression(stmt->header);
				}
				wire(currentPrev, currentPrevPort, id, 0);
				break; // Return ends this chain
			}
			else if (stmt->kind == StmtNode::Kind::If)
			{
				const QtNodes::NodeId id = model.addNode(IfBranchNodeModel::Name());
				stats.nodesCreated++;
				model.setNodeData(id, QtNodes::NodeRole::Position, QPointF(curX, startY));
				if (auto *m = model.delegateModel<IfBranchNodeModel>(id))
				{
					m->setConditionText(stmt->header);
				}
				wire(currentPrev, currentPrevPort, id, 0);

				double childBottom = startY + 130.0;
				if (!stmt->branchA.empty())
				{
					const double hA = emitChain(stmt->branchA, id, 0, curX + kStepX, startY - 30.0);
					childBottom = std::max(childBottom, startY - 30.0 + hA);
				}
				if (!stmt->branchB.empty())
				{
					const double falseY = std::max(startY + kBranchGapY, childBottom + 20.0);
					const double hB = emitChain(stmt->branchB, id, 1, curX + kStepX, falseY);
					childBottom = std::max(childBottom, falseY + hB);
				}

				maxBottomY = std::max(maxBottomY, childBottom);
				// Continue remaining sibling statements below the branch
				startY = childBottom + 30.0;
				currentPrev = id;
				currentPrevPort = stmt->branchB.empty() ? 1 : 0;
				curX += kStepX * 0.5;
			}
			else if (stmt->kind == StmtNode::Kind::Loop)
			{
				const QtNodes::NodeId id = model.addNode(LoopNodeModel::Name());
				stats.nodesCreated++;
				model.setNodeData(id, QtNodes::NodeRole::Position, QPointF(curX, startY));
				if (auto *m = model.delegateModel<LoopNodeModel>(id))
				{
					m->setLoop(stmt->loopKind, stmt->header);
				}
				wire(currentPrev, currentPrevPort, id, 0);

				if (!stmt->branchA.empty())
				{
					const double hBody = emitChain(stmt->branchA, id, 0, curX + kStepX, startY - 25.0);
					maxBottomY = std::max(maxBottomY, startY - 25.0 + hBody);
				}

				// Done pin continues the outer sequence
				currentPrev = id;
				currentPrevPort = 1;
				startY = maxBottomY + 25.0;
				curX += kStepX * 0.5;
			}
		}

		return std::max(140.0, maxBottomY - startY);
	}
};

} // namespace

CSharpConversionResult importCSharpFileToGraph(
	const QString &filePath,
	QtNodes::DataFlowGraphModel &model,
	const QPointF &origin)
{
	CSharpConversionResult res;

	QFile file(filePath);
	if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text))
	{
		res.error = QStringLiteral("Cannot open C# file: %1").arg(filePath);
		return res;
	}

	QTextStream stream(&file);
	const QString cleanCode = stripCommentsAndDirectives(stream.readAll());

	// 1. Find primary class & its body
	static const QRegularExpression classRe(
		QStringLiteral(R"(\b(?:public|internal|private|protected)?\s*(?:static|abstract|sealed)?\s*(?:partial\s+)?class\s+([A-Za-z_][A-Za-z0-9_]*)[^{]*\{)"));
	const QRegularExpressionMatch classMatch = classRe.match(cleanCode);

	QString classBody = cleanCode;
	if (classMatch.hasMatch())
	{
		res.className = classMatch.captured(1);
		const int openBrace = classMatch.capturedEnd() - 1;
		const int closeBrace = findMatchingDelimiter(cleanCode, openBrace, QLatin1Char('{'), QLatin1Char('}'));
		if (closeBrace > openBrace)
		{
			classBody = cleanCode.mid(openBrace + 1, closeBrace - openBrace - 1);
		}
	}
	else
	{
		res.className = QFileInfo(filePath).completeBaseName();
	}

	// 2. Scan top-level members inside classBody (fields + methods)
	std::vector<ParsedField> fields;
	std::vector<ParsedMethod> methods;
	QSet<QString> seenFields;

	int pos = 0;
	const int bodyLen = classBody.size();
	bool nextHasShowInEditor = false;

	while (pos < bodyLen)
	{
		skipWhitespace(classBody, pos);
		if (pos >= bodyLen)
			break;

		// Skip attributes [ShowInEditor], [Parameter(...)]
		if (classBody[pos] == QLatin1Char('['))
		{
			const int closeBr = findMatchingDelimiter(classBody, pos, QLatin1Char('['), QLatin1Char(']'));
			if (closeBr < 0)
				break;
			const QString attrText = classBody.mid(pos, closeBr - pos + 1);
			if (attrText.contains(QStringLiteral("ShowInEditor")))
				nextHasShowInEditor = true;
			pos = closeBr + 1;
			continue;
		}

		// Read declaration header up to ';' or '{'
		const int declStart = pos;
		int parenDepth = 0;
		bool foundBrace = false;
		bool foundSemi = false;
		while (pos < bodyLen)
		{
			const QChar c = classBody[pos];
			if (c == QLatin1Char('('))
				++parenDepth;
			else if (c == QLatin1Char(')') && parenDepth > 0)
				--parenDepth;
			else if (c == QLatin1Char('{') && parenDepth == 0)
			{
				foundBrace = true;
				break;
			}
			else if (c == QLatin1Char(';') && parenDepth == 0)
			{
				foundSemi = true;
				break;
			}
			++pos;
		}

		const QString header = normalizeSpaces(classBody.mid(declStart, pos - declStart));

		if (foundSemi)
		{
			++pos;
			// Try parsing as field declaration
			static const QRegularExpression fieldRe(
				QStringLiteral(R"(^(?:(?:public|private|protected|internal|static|readonly|const)\s+)*([A-Za-z_][A-Za-z0-9_.<>?]*)\s+([A-Za-z_][A-Za-z0-9_]*)(?:\s*=\s*(.+))?$)"));
			if (auto m = fieldRe.match(header); m.hasMatch())
			{
				const QString fType = m.captured(1);
				const QString fName = m.captured(2);
				const QString fInit = m.captured(3).trimmed();
				if (!seenFields.contains(fName) &&
					(nextHasShowInEditor || header.startsWith(QStringLiteral("public"))))
				{
					seenFields.insert(fName);
					fields.push_back(ParsedField{fType, fName, fInit, nextHasShowInEditor});
				}
			}
			nextHasShowInEditor = false;
		}
		else if (foundBrace)
		{
			const int closeBrace = findMatchingDelimiter(classBody, pos, QLatin1Char('{'), QLatin1Char('}'));
			if (closeBrace < 0)
				break;

			const QString memberBody = classBody.mid(pos + 1, closeBrace - pos - 1);
			pos = closeBrace + 1;

			// Skip nested enum / struct / class / property (no parentheses)
			if (!header.contains(QStringLiteral("enum ")) &&
				!header.contains(QStringLiteral("struct ")) &&
				!header.contains(QStringLiteral("class ")) &&
				header.contains(QLatin1Char('(')))
			{
				static const QRegularExpression methodRe(
					QStringLiteral(R"(([A-Za-z_][A-Za-z0-9_]*)\s*\(([^)]*)\)$)"));
				if (auto m = methodRe.match(header); m.hasMatch())
				{
					const QString mName = m.captured(1);
					const QString mParams = m.captured(2).trimmed();
					if (mName != res.className)
					{
						ParsedMethod pm;
						pm.name = mName;
						pm.params = mParams;
						pm.body = memberBody;
						if (mName == QStringLiteral("Init"))
							pm.priority = 0;
						else if (mName == QStringLiteral("Update"))
							pm.priority = 1;
						else if (mName == QStringLiteral("UpdatePhysics"))
							pm.priority = 2;
						else if (mName == QStringLiteral("Shutdown"))
							pm.priority = 3;
						else if (header.startsWith(QStringLiteral("public")))
							pm.priority = 5;
						else
							pm.priority = 10;
						methods.push_back(std::move(pm));
					}
				}
			}
			nextHasShowInEditor = false;
		}
		else
		{
			break;
		}
	}

	// Prioritize UNIGINE lifecycle methods first
	std::stable_sort(methods.begin(), methods.end(), [](const ParsedMethod &a, const ParsedMethod &b) {
		return a.priority < b.priority;
	});

	constexpr int kMaxVars = 10;
	constexpr int kMaxMethods = 8;

	GraphLayoutBuilder builder{model, res, {}};

	// 3. Spawn Variable nodes on the left column
	double varY = origin.y();
	int varCount = 0;
	for (const ParsedField &f : fields)
	{
		if (varCount >= kMaxVars)
			break;
		const QtNodes::NodeId vid = model.addNode(ScriptVariableNodeModel::Name());
		res.nodesCreated++;
		model.setNodeData(vid, QtNodes::NodeRole::Position, QPointF(origin.x() - 340.0, varY));
		if (auto *vm = model.delegateModel<ScriptVariableNodeModel>(vid))
		{
			vm->setVariable(f.name, f.csType, f.initValue, f.showInEditor);
		}
		builder.variableNodes[f.name] = vid;
		varY += 125.0;
		++varCount;
	}

	// 4. Spawn Method entry nodes & expand their bodies into connected Exec chains
	double methodY = origin.y();
	int methodCount = 0;
	for (const ParsedMethod &pm : methods)
	{
		if (methodCount >= kMaxMethods)
			break;

		const QtNodes::NodeId entryId = model.addNode(MethodEntryNodeModel::Name());
		res.nodesCreated++;
		model.setNodeData(entryId, QtNodes::NodeRole::Position, QPointF(origin.x(), methodY));
		if (auto *em = model.delegateModel<MethodEntryNodeModel>(entryId))
		{
			em->setSignature(pm.name, pm.params);
		}

		auto stmts = parseBlock(pm.body, 0, pm.body.size(), 0);
		double usedHeight = 140.0;
		if (!stmts.empty())
		{
			usedHeight = builder.emitChain(stmts, entryId, 0, origin.x() + GraphLayoutBuilder::kStepX, methodY);
		}

		methodY += usedHeight + 80.0;
		++methodCount;
		res.methodsConverted++;
	}

	res.ok = (res.nodesCreated > 0);
	if (!res.ok)
	{
		res.error = QStringLiteral("No fields or methods found in %1").arg(QFileInfo(filePath).fileName());
	}
	return res;
}

// ---- Export Visual Flow Graph back to C# UNIGINE Component ----

namespace
{

QtNodes::NodeId findNextExecNode(
	const QtNodes::DataFlowGraphModel &model,
	QtNodes::NodeId nodeId,
	QtNodes::PortIndex outPort)
{
	const auto conns = model.connections(nodeId, QtNodes::PortType::Out, outPort);
	for (const auto &cid : conns)
	{
		if (cid.outNodeId == nodeId && cid.outPortIndex == outPort && cid.inPortIndex == 0)
			return cid.inNodeId;
	}
	return QtNodes::InvalidNodeId;
}

void emitCSharpChain(
	QtNodes::DataFlowGraphModel &model,
	QtNodes::NodeId startId,
	int indentLevel,
	QStringList &lines,
	std::unordered_set<QtNodes::NodeId> &visited)
{
	QtNodes::NodeId cur = startId;
	const QString indent(indentLevel, QLatin1Char('\t'));

	while (cur != QtNodes::InvalidNodeId && !visited.count(cur))
	{
		visited.insert(cur);

		if (auto *stmt = model.delegateModel<StatementNodeModel>(cur))
		{
			QString line = stmt->code().trimmed();
			if (!line.isEmpty())
			{
				if (!line.endsWith(QLatin1Char(';')) && !line.endsWith(QLatin1Char('}')))
					line += QLatin1Char(';');
				lines << (indent + line);
			}
			cur = findNextExecNode(model, cur, 0);
		}
		else if (auto *ret = model.delegateModel<ReturnNodeModel>(cur))
		{
			const QString expr = ret->returnExpression().trimmed();
			lines << (expr.isEmpty() ? (indent + QStringLiteral("return;"))
									 : (indent + QStringLiteral("return %1;").arg(expr)));
			break;
		}
		else if (auto *branch = model.delegateModel<IfBranchNodeModel>(cur))
		{
			lines << (indent + QStringLiteral("if (%1)").arg(branch->conditionText()));
			lines << (indent + QStringLiteral("{"));
			const QtNodes::NodeId trueNext = findNextExecNode(model, cur, 0);
			emitCSharpChain(model, trueNext, indentLevel + 1, lines, visited);
			lines << (indent + QStringLiteral("}"));

			const QtNodes::NodeId falseNext = findNextExecNode(model, cur, 1);
			if (falseNext != QtNodes::InvalidNodeId)
			{
				lines << (indent + QStringLiteral("else"));
				lines << (indent + QStringLiteral("{"));
				emitCSharpChain(model, falseNext, indentLevel + 1, lines, visited);
				lines << (indent + QStringLiteral("}"));
			}
			break;
		}
		else if (auto *loop = model.delegateModel<LoopNodeModel>(cur))
		{
			lines << (indent + QStringLiteral("%1 (%2)").arg(loop->loopKind(), loop->loopHeader()));
			lines << (indent + QStringLiteral("{"));
			const QtNodes::NodeId bodyNext = findNextExecNode(model, cur, 0);
			emitCSharpChain(model, bodyNext, indentLevel + 1, lines, visited);
			lines << (indent + QStringLiteral("}"));

			cur = findNextExecNode(model, cur, 1);
		}
		else
		{
			break;
		}
	}
}

} // namespace

QString exportGraphToCSharp(QtNodes::DataFlowGraphModel &model, const QString &className)
{
	QStringList lines;
	lines << QStringLiteral("using Unigine;");
	lines << QString();
	lines << QStringLiteral("public class %1 : Component").arg(className);
	lines << QStringLiteral("{");

	// 1. Export ScriptVariable nodes as fields
	bool hasFields = false;
	for (QtNodes::NodeId id : model.allNodeIds())
	{
		if (auto *v = model.delegateModel<ScriptVariableNodeModel>(id))
		{
			if (v->showInEditor())
				lines << QStringLiteral("\t[ShowInEditor]");
			QString decl = QStringLiteral("\tpublic %1 %2").arg(v->csType(), v->varName());
			if (!v->initialValue().trimmed().isEmpty())
				decl += QStringLiteral(" = %1").arg(v->initialValue().trimmed());
			decl += QLatin1Char(';');
			lines << decl;
			hasFields = true;
		}
	}

	if (hasFields)
		lines << QString();

	// 2. Export MethodEntry nodes and their Exec chains
	bool hasMethods = false;
	for (QtNodes::NodeId id : model.allNodeIds())
	{
		if (auto *m = model.delegateModel<MethodEntryNodeModel>(id))
		{
			lines << QStringLiteral("\tprivate void %1(%2)").arg(m->methodName(), m->paramsText());
			lines << QStringLiteral("\t{");
			std::unordered_set<QtNodes::NodeId> visited;
			const QtNodes::NodeId first = findNextExecNode(model, id, 0);
			emitCSharpChain(model, first, 2, lines, visited);
			lines << QStringLiteral("\t}");
			lines << QString();
			hasMethods = true;
		}
	}

	if (!hasMethods)
	{
		lines << QStringLiteral("\tprivate void Init()");
		lines << QStringLiteral("\t{");
		lines << QStringLiteral("\t\tLog.Message(\"%1 initialized\\n\");").arg(className);
		lines << QStringLiteral("\t}");
	}

	lines << QStringLiteral("}");
	return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

} // namespace LogicGraph
