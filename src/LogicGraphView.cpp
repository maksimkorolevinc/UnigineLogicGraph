#include "LogicGraphView.h"
#include "NodePaletteWidget.h"

#include <UnigineFileSystem.h>
#include <UnigineGUID.h>
#include <UnigineLog.h>
#include <editor/UnigineAssetManager.h>
#include <editor/UnigineSelection.h>
#include <editor/UnigineSelector.h>

#include <QDataStream>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <cstring>

namespace LogicGraph
{

namespace
{

const QString kUnigineAssetsMime = QStringLiteral("application/unigine.assets.list");

void appendUniqueValid(QStringList &out, QSet<QString> &seen, const QString &path)
{
	if (path.isEmpty())
		return;
	const QString normalized = QFileInfo(path).absoluteFilePath();
	if (!normalized.isEmpty() && QFileInfo::exists(normalized) && !seen.contains(normalized))
	{
		seen.insert(normalized);
		out.push_back(normalized);
	}
}

} // namespace

LogicGraphView::LogicGraphView(QtNodes::BasicGraphicsScene *scene, QWidget *parent)
	: QtNodes::GraphicsView(scene, parent)
{
	setAcceptDrops(true);
	if (viewport())
		viewport()->setAcceptDrops(true);
}

QString LogicGraphView::resolveUnigineOrLocalPath(const QString &candidate)
{
	QString s = candidate.trimmed();
	if (s.isEmpty())
		return {};

	// Strip quotes if any
	if (s.size() >= 2 && s.front() == QLatin1Char('"') && s.back() == QLatin1Char('"'))
		s = s.mid(1, s.size() - 2);

	// 1. Direct local filesystem path
	if (QFileInfo::exists(s))
		return QFileInfo(s).absoluteFilePath();

	// 2. file:/// URL
	if (s.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive))
	{
		const QUrl url(s);
		if (url.isLocalFile() && QFileInfo::exists(url.toLocalFile()))
			return QFileInfo(url.toLocalFile()).absoluteFilePath();
	}

	// 3. UNIGINE guid://... or 40-char hex GUID
	QString maybeGuid = s;
	if (maybeGuid.startsWith(QStringLiteral("guid://"), Qt::CaseInsensitive))
		maybeGuid = maybeGuid.mid(7);

	static const QRegularExpression hexGuidRe(QStringLiteral("^[0-9a-fA-F]{40}$"));
	if (hexGuidRe.match(maybeGuid).hasMatch())
	{
		const Unigine::UGUID guid(maybeGuid.toUtf8().constData());
		if (guid.isValid())
		{
			const Unigine::String assetVPath = UnigineEditor::AssetManager::getAssetPathFromGUID(guid);
			if (!assetVPath.empty())
			{
				const Unigine::String absPath = Unigine::FileSystem::getAbsolutePath(assetVPath.get());
				if (!absPath.empty())
				{
					const QString qAbs = QString::fromUtf8(absPath.get());
					if (QFileInfo::exists(qAbs))
						return QFileInfo(qAbs).absoluteFilePath();
				}
			}

			const Unigine::String absDirect = Unigine::FileSystem::getAbsolutePath(guid);
			if (!absDirect.empty())
			{
				const QString qAbs = QString::fromUtf8(absDirect.get());
				if (QFileInfo::exists(qAbs))
					return QFileInfo(qAbs).absoluteFilePath();
			}
		}
	}

	// 4. Virtual UNIGINE asset path (e.g. "first_person_controller/components/FirstPersonController.cs")
	const Unigine::String absFromVirtual = Unigine::FileSystem::getAbsolutePath(s.toUtf8().constData());
	if (!absFromVirtual.empty())
	{
		const QString qAbs = QString::fromUtf8(absFromVirtual.get());
		if (QFileInfo::exists(qAbs))
			return QFileInfo(qAbs).absoluteFilePath();
	}

	return {};
}

QStringList LogicGraphView::extractPathsFromMime(const QMimeData *mime)
{
	QStringList result;
	QSet<QString> seen;
	if (!mime)
		return result;

	// 1. Standard URLs (Windows Explorer & Qt drags)
	if (mime->hasUrls())
	{
		for (const QUrl &url : mime->urls())
		{
			if (url.isLocalFile())
				appendUniqueValid(result, seen, url.toLocalFile());
			else
				appendUniqueValid(result, seen, resolveUnigineOrLocalPath(url.toString()));
		}
	}

	// 2. UNIGINE Editor Asset Browser drag format: "application/unigine.assets.list"
	if (mime->hasFormat(kUnigineAssetsMime))
	{
		const QByteArray raw = mime->data(kUnigineAssetsMime);

		// 2a. Try QDataStream of QStringList / QString items
		{
			QDataStream ds(raw);
			QStringList list;
			ds >> list;
			if (ds.status() == QDataStream::Ok && !list.isEmpty())
			{
				for (const QString &item : list)
					appendUniqueValid(result, seen, resolveUnigineOrLocalPath(item));
			}
		}
		if (result.isEmpty())
		{
			QDataStream ds(raw);
			while (!ds.atEnd())
			{
				QString item;
				ds >> item;
				if (ds.status() != QDataStream::Ok || item.isEmpty())
					break;
				appendUniqueValid(result, seen, resolveUnigineOrLocalPath(item));
			}
		}

		// 2b. Scan raw bytes as UTF-8 and UTF-16 for 40-char hex GUIDs or .cs/.ugraph paths
		auto scanText = [&](const QString &text) {
			static const QRegularExpression guidMatchRe(QStringLiteral("[0-9a-fA-F]{40}"));
			auto itG = guidMatchRe.globalMatch(text);
			while (itG.hasNext())
			{
				const QString hex = itG.next().captured(0);
				appendUniqueValid(result, seen, resolveUnigineOrLocalPath(hex));
			}

			static const QRegularExpression pathMatchRe(QStringLiteral(R"(([A-Za-z0-9_./:\\ -]+\.(?:cs|ugraph|json)))"),
				QRegularExpression::CaseInsensitiveOption);
			auto itP = pathMatchRe.globalMatch(text);
			while (itP.hasNext())
			{
				appendUniqueValid(result, seen, resolveUnigineOrLocalPath(itP.next().captured(1)));
			}
		};

		if (result.isEmpty())
		{
			scanText(QString::fromUtf8(raw));
			if (raw.size() >= 4)
			{
				scanText(QString::fromUtf16(
					reinterpret_cast<const char16_t *>(raw.constData()),
					static_cast<qsizetype>(raw.size() / 2)));
			}
		}

		// 2c. Fallback: UNIGINE Asset Browser also puts raw binary 20-byte UGUIDs or keeps assets selected
		if (result.isEmpty() && raw.size() >= 20 && (raw.size() % 20 == 0 || (raw.size() - 4) % 20 == 0))
		{
			const int startOffset = (raw.size() % 20 == 0) ? 0 : 4;
			for (int off = startOffset; off + 20 <= raw.size(); off += 20)
			{
				unsigned char buf[20];
				std::memcpy(buf, raw.constData() + off, 20);
				const Unigine::UGUID guid(buf);
				if (guid.isValid())
				{
					const Unigine::String assetVPath = UnigineEditor::AssetManager::getAssetPathFromGUID(guid);
					if (!assetVPath.empty())
					{
						appendUniqueValid(result, seen, resolveUnigineOrLocalPath(QString::fromUtf8(assetVPath.get())));
					}
				}
			}
		}

		// 2d. Fallback: check current Asset Browser Selection (runtimes / properties)
		if (result.isEmpty())
		{
			auto resolveSelector = [&](const UnigineEditor::SelectorGUIDs *sel) {
				if (!sel || sel->empty())
					return;
				for (const Unigine::UGUID &guid : sel->getGUIDs())
				{
					const Unigine::String vpath = UnigineEditor::AssetManager::getAssetPathFromGUID(guid);
					if (!vpath.empty())
						appendUniqueValid(result, seen, resolveUnigineOrLocalPath(QString::fromUtf8(vpath.get())));
					const Unigine::String direct = Unigine::FileSystem::getAbsolutePath(guid);
					if (!direct.empty())
						appendUniqueValid(result, seen, resolveUnigineOrLocalPath(QString::fromUtf8(direct.get())));
				}
			};
			resolveSelector(UnigineEditor::Selection::getSelectorRuntimes());
			resolveSelector(UnigineEditor::Selection::getSelectorProperties());
		}
	}

	// 3. Plain text fallback (e.g. paths copied/dragged as text)
	if (result.isEmpty() && mime->hasText())
	{
		const QStringList lines = mime->text().split(QRegularExpression(QStringLiteral("[\r\n]+")), Qt::SkipEmptyParts);
		for (const QString &line : lines)
			appendUniqueValid(result, seen, resolveUnigineOrLocalPath(line));
	}

	return result;
}

bool LogicGraphView::canAcceptMime(const QMimeData *mime)
{
	if (!mime)
		return false;

	if (mime->hasFormat(QString::fromLatin1(kNodeTypeMimeFormat)))
		return true;

	if (mime->hasFormat(kUnigineAssetsMime))
		return true;

	if (mime->hasUrls())
	{
		for (const QUrl &url : mime->urls())
		{
			const QString p = url.isLocalFile() ? url.toLocalFile() : url.toString();
			if (p.endsWith(QStringLiteral(".cs"), Qt::CaseInsensitive) ||
				p.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive) ||
				p.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive))
			{
				return true;
			}
		}
	}

	if (mime->hasText())
	{
		const QString t = mime->text().trimmed();
		if (t.endsWith(QStringLiteral(".cs"), Qt::CaseInsensitive) ||
			t.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive))
		{
			return true;
		}
	}

	return false;
}

void LogicGraphView::dragEnterEvent(QDragEnterEvent *event)
{
	if (canAcceptMime(event->mimeData()))
	{
		event->acceptProposedAction();
		return;
	}
	QtNodes::GraphicsView::dragEnterEvent(event);
}

void LogicGraphView::dragMoveEvent(QDragMoveEvent *event)
{
	if (canAcceptMime(event->mimeData()))
	{
		event->acceptProposedAction();
		return;
	}
	QtNodes::GraphicsView::dragMoveEvent(event);
}

void LogicGraphView::dropEvent(QDropEvent *event)
{
	const QMimeData *mime = event->mimeData();
	if (!mime)
	{
		QtNodes::GraphicsView::dropEvent(event);
		return;
	}

	const QPointF scenePos = mapToScene(event->position().toPoint());

	// 1. Node dragged from our left Node Palette
	if (mime->hasFormat(QString::fromLatin1(kNodeTypeMimeFormat)))
	{
		const QString nodeType = QString::fromUtf8(mime->data(QString::fromLatin1(kNodeTypeMimeFormat)));
		if (!nodeType.isEmpty())
		{
			Q_EMIT nodeTypeDropped(nodeType, scenePos);
			event->acceptProposedAction();
			return;
		}
	}

	// 2. Files dragged from Windows Explorer or UNIGINE Asset Browser
	const QStringList paths = extractPathsFromMime(mime);
	QStringList csharpFiles;
	QString graphFile;

	for (const QString &p : paths)
	{
		if (p.endsWith(QStringLiteral(".cs"), Qt::CaseInsensitive))
		{
			csharpFiles.push_back(p);
		}
		else if (graphFile.isEmpty() &&
			(p.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive) ||
				p.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)))
		{
			graphFile = p;
		}
	}

	if (!csharpFiles.isEmpty())
	{
		Q_EMIT csharpFilesDropped(csharpFiles, scenePos);
		event->acceptProposedAction();
		return;
	}

	if (!graphFile.isEmpty())
	{
		Q_EMIT graphFileDropped(graphFile);
		event->acceptProposedAction();
		return;
	}

	// Log unrecognized drop MIME formats so debugging is trivial if UNIGINE adds a new asset format
	const QString formats = mime->formats().join(QStringLiteral(", "));
	Unigine::Log::message("[LogicGraph] Ignored drop (no .cs/.ugraph resolved). MIME formats: %s\n",
		formats.toUtf8().constData());

	QtNodes::GraphicsView::dropEvent(event);
}

} // namespace LogicGraph
