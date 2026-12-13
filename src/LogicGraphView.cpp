#include "LogicGraphView.h"
#include "NodePaletteWidget.h"
#include "editor/CommentBoxGraphicsItem.h"

#include <QtNodes/AbstractGraphModel>
#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/internal/ConnectionGraphicsObject.hpp>
#include <QtNodes/internal/ConnectionState.hpp>
#include <QtNodes/internal/NodeGraphicsObject.hpp>
#include <QtNodes/internal/locateNode.hpp>

#include <UnigineEngine.h>
#include <UnigineFileSystem.h>
#include <UnigineGUID.h>
#include <UnigineLog.h>
#include <editor/UnigineAssetManager.h>
#include <editor/UnigineSelection.h>
#include <editor/UnigineSelector.h>

#include <QAction>
#include <QContextMenuEvent>
#include <QDataStream>
#include <QDir>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsProxyWidget>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>
#include <QUrl>

#include <cstring>

namespace LogicGraph
{

namespace
{

const QString kUnigineAssetsPrefix = QStringLiteral("application/unigine.assets.");

bool isSafeFilenameCandidate(const QString &s)
{
	if (s.isEmpty() || s.size() > 512)
		return false;
	for (QChar ch : s)
	{
		if (ch.unicode() < 32 || ch.unicode() == 127)
			return false;
	}
	return true;
}

void appendUniqueValid(QStringList &out, QSet<QString> &seen, const QString &path)
{
	if (path.isEmpty())
		return;
	const QFileInfo fi(path);
	if (!fi.exists() || !fi.isFile())
		return;
	const QString normalized = fi.absoluteFilePath();
	if (!normalized.isEmpty() && !seen.contains(normalized))
	{
		seen.insert(normalized);
		out.push_back(normalized);
	}
}

QString getResolvedDataDir()
{
	Unigine::Engine *engine = Unigine::Engine::get();
	if (!engine)
		return {};

	const QString rawData = QString::fromUtf8(engine->getDataPath());
	const QString rawApp = QString::fromUtf8(engine->getAppPath());

	if (!rawData.isEmpty())
	{
		QFileInfo fi(rawData);
		if (fi.isAbsolute() && fi.isDir())
			return fi.absoluteFilePath();

		if (!rawApp.isEmpty())
		{
			const QString combined = QDir(rawApp).cleanPath(QDir(rawApp).filePath(rawData));
			if (QDir(combined).exists())
				return QFileInfo(combined).absoluteFilePath();
		}

		if (QDir(rawData).exists())
			return QFileInfo(rawData).absoluteFilePath();
	}

	if (!rawApp.isEmpty())
	{
		const QString fallback = QDir(rawApp).cleanPath(QDir(rawApp).filePath(QStringLiteral("../data")));
		if (QDir(fallback).exists())
			return QFileInfo(fallback).absoluteFilePath();
	}

	return {};
}

QString resolveVirtualPathToDisk(const QString &virtualPath)
{
	QString vp = virtualPath.trimmed();
	if (vp.isEmpty())
		return {};

	if (QFileInfo(vp).isFile())
		return QFileInfo(vp).absoluteFilePath();

	// 1. Try joining with resolved Engine data directory FIRST!
	//    (FileSystem::getAbsolutePath on a .cs asset often resolves to its compiled .runtimes/.../*.prop file!)
	const QString dataPath = getResolvedDataDir();
	if (!dataPath.isEmpty())
	{
		QString rel = vp;
		while (rel.startsWith(QLatin1Char('/')) || rel.startsWith(QLatin1Char('\\')))
			rel.remove(0, 1);

		if (!rel.isEmpty())
		{
			const QString joined = QDir(dataPath).filePath(rel);
			if (QFileInfo(joined).isFile())
				return QFileInfo(joined).absoluteFilePath();

			if (rel.startsWith(QStringLiteral("data/"), Qt::CaseInsensitive) ||
				rel.startsWith(QStringLiteral("data\\"), Qt::CaseInsensitive))
			{
				const QString sub = rel.mid(5);
				if (!sub.isEmpty())
				{
					const QString joined2 = QDir(dataPath).filePath(sub);
					if (QFileInfo(joined2).isFile())
						return QFileInfo(joined2).absoluteFilePath();
				}
			}
		}
	}

	// 2. Fallback: FileSystem::getAbsolutePath (only if it returns a matching .cs/.ugraph/.json file, not .runtimes/*.prop)
	const Unigine::String absFs = Unigine::FileSystem::getAbsolutePath(vp.toUtf8().constData());
	if (!absFs.empty())
	{
		const QString qAbs = QString::fromUtf8(absFs.get());
		if (QFileInfo(qAbs).isFile() && !qAbs.endsWith(QStringLiteral(".prop"), Qt::CaseInsensitive))
			return QFileInfo(qAbs).absoluteFilePath();
	}

	return {};
}

QString findScriptByGuidInMetaFiles(const QString &hexGuid)
{
	if (hexGuid.size() != 40)
		return {};

	const QString dataPath = getResolvedDataDir();
	if (dataPath.isEmpty() || !QDir(dataPath).exists())
		return {};

	const QByteArray needle = hexGuid.toLower().toUtf8();
	QDirIterator it(
		dataPath,
		{QStringLiteral("*.cs.meta"), QStringLiteral("*.ugraph.meta")},
		QDir::Files,
		QDirIterator::Subdirectories);

	while (it.hasNext())
	{
		const QString metaPath = it.next();
		QFile f(metaPath);
		if (!f.open(QIODevice::ReadOnly))
			continue;
		const QByteArray content = f.readAll().toLower();
		if (content.contains(needle))
		{
			const QString assetPath = metaPath.left(metaPath.size() - 5); // strip ".meta"
			if (QFileInfo(assetPath).isFile())
				return QFileInfo(assetPath).absoluteFilePath();
		}
	}

	return {};
}

QString resolveGuidToAbsoluteFile(const Unigine::UGUID &guid)
{
	if (!guid.isValid())
		return {};

	// 1. Direct Asset GUID -> virtual asset path -> disk file
	const Unigine::String assetVPath = UnigineEditor::AssetManager::getAssetPathFromGUID(guid);
	if (!assetVPath.empty())
	{
		const QString resolved = resolveVirtualPathToDisk(QString::fromUtf8(assetVPath.get()));
		if (!resolved.isEmpty())
			return resolved;
	}

	// 2. Direct FileSystem GUID lookup
	const Unigine::String absDirect = Unigine::FileSystem::getAbsolutePath(guid);
	if (!absDirect.empty())
	{
		const QString qAbs = QString::fromUtf8(absDirect.get());
		if (QFileInfo(qAbs).isFile() &&
			(qAbs.endsWith(QStringLiteral(".cs"), Qt::CaseInsensitive) ||
				qAbs.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive) ||
				qAbs.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)))
		{
			return QFileInfo(qAbs).absoluteFilePath();
		}
	}

	const Unigine::String virtDirect = Unigine::FileSystem::getVirtualPath(guid);
	if (!virtDirect.empty())
	{
		const QString resolved = resolveVirtualPathToDisk(QString::fromUtf8(virtDirect.get()));
		if (!resolved.isEmpty() &&
			(resolved.endsWith(QStringLiteral(".cs"), Qt::CaseInsensitive) ||
				resolved.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive) ||
				resolved.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)))
		{
			return resolved;
		}
	}

	// 3. Direct .meta scan inside Engine data_path (fast & exact for .cs/.ugraph)
	const QString hex = QString::fromUtf8(guid.makeString().get());
	const QString fromMeta = findScriptByGuidInMetaFiles(hex);
	if (!fromMeta.isEmpty())
		return fromMeta;

	// 4. Runtime GUID lookup against AssetManager .cs / .ugraph assets
	const Unigine::Vector<Unigine::String> allAssets = UnigineEditor::AssetManager::getAssetPaths();
	for (const Unigine::String &vpath : allAssets)
	{
		const QString qv = QString::fromUtf8(vpath.get());
		if (!qv.endsWith(QStringLiteral(".cs"), Qt::CaseInsensitive) &&
			!qv.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive))
		{
			continue;
		}

		if (UnigineEditor::AssetManager::getAssetGUIDFromPath(vpath.get()) == guid)
		{
			const QString resolved = resolveVirtualPathToDisk(qv);
			if (!resolved.isEmpty())
				return resolved;
		}

		const Unigine::Vector<Unigine::UGUID> runtimes = UnigineEditor::AssetManager::getRuntimeGUIDs(vpath.get());
		for (const Unigine::UGUID &rtGuid : runtimes)
		{
			if (rtGuid == guid)
			{
				const QString resolved = resolveVirtualPathToDisk(qv);
				if (!resolved.isEmpty())
					return resolved;
			}
		}
	}

	return {};
}

} // namespace

LogicGraphView::LogicGraphView(QtNodes::BasicGraphicsScene *scene, QWidget *parent)
	: QtNodes::GraphicsView(scene, parent)
{
	setAcceptDrops(true);
	if (viewport())
		viewport()->setAcceptDrops(true);

	// Disable QtNodes' built-in Cut/Copy/Paste/Duplicate/Delete/Undo/Redo QActions so
	// LogicGraphWindow owns unified document-level undo & clipboard handling.
	const auto builtinActions = actions();
	for (QAction *act : builtinActions)
	{
		if (act && act != clearSelectionAction())
		{
			removeAction(act);
			act->setEnabled(false);
			act->setShortcut(QKeySequence());
		}
	}
}

QString LogicGraphView::resolveUnigineOrLocalPath(const QString &candidate)
{
	QString s = candidate.trimmed();
	if (!isSafeFilenameCandidate(s))
		return {};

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
		const QString resolved = resolveGuidToAbsoluteFile(guid);
		if (!resolved.isEmpty())
			return resolved;

		const QString fromMeta = findScriptByGuidInMetaFiles(maybeGuid);
		if (!fromMeta.isEmpty())
			return fromMeta;
	}

	// 4. Virtual UNIGINE asset path (only try if it looks like a valid relative path with .cs/.ugraph/.json)
	if (s.endsWith(QStringLiteral(".cs"), Qt::CaseInsensitive) ||
		s.endsWith(QStringLiteral(".ugraph"), Qt::CaseInsensitive) ||
		s.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive))
	{
		const QString resolved = resolveVirtualPathToDisk(s);
		if (!resolved.isEmpty())
			return resolved;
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

	// 2. Inspect ALL UNIGINE Asset Browser MIME formats:
	//    application/unigine.assets.list
	//    application/unigine.assets.list.assets
	//    application/unigine.assets.list.runtimes
	bool hasUnigineAssets = false;
	const QStringList allFormats = mime->formats();

	auto scanPayload = [&](const QByteArray &raw) {
		if (raw.isEmpty())
			return;

		// 2a. UNIGINE Editor serializes asset/runtime GUIDs as sequential QStrings in Big-Endian QDataStream
		//     e.g. [uint32 byteLen=0x00000050][40 x UTF-16BE chars "0267e4ad..."]
		{
			QDataStream ds(raw);
			ds.setByteOrder(QDataStream::BigEndian);
			while (!ds.atEnd())
			{
				QString item;
				ds >> item;
				if (ds.status() != QDataStream::Ok || item.isEmpty())
					break;
				const QString resolved = resolveUnigineOrLocalPath(item);
				if (resolved.isEmpty())
				{
					Unigine::Log::message("[LogicGraph] Decoded asset token '%s' but could not resolve to disk.\n",
						item.toUtf8().constData());
				}
				else
				{
					appendUniqueValid(result, seen, resolved);
				}
			}
		}

		// 2b. Scan UTF-8 and UTF-16LE representations for 40-char hex GUIDs and .cs/.ugraph paths
		if (result.isEmpty())
		{
			auto scanText = [&](const QString &text) {
				static const QRegularExpression guidMatchRe(QStringLiteral("[0-9a-fA-F]{40}"));
				auto itG = guidMatchRe.globalMatch(text);
				while (itG.hasNext())
				{
					appendUniqueValid(result, seen, resolveUnigineOrLocalPath(itG.next().captured(0)));
				}

				static const QRegularExpression pathMatchRe(
					QStringLiteral(R"(([A-Za-z0-9_./:\\ -]+\.(?:cs|ugraph|json)))"),
					QRegularExpression::CaseInsensitiveOption);
				auto itP = pathMatchRe.globalMatch(text);
				while (itP.hasNext())
				{
					appendUniqueValid(result, seen, resolveUnigineOrLocalPath(itP.next().captured(1)));
				}
			};

			scanText(QString::fromLatin1(raw));
			if (raw.size() >= 4)
			{
				// UTF-16LE
				scanText(QString::fromUtf16(
					reinterpret_cast<const char16_t *>(raw.constData()),
					static_cast<qsizetype>(raw.size() / 2)));

				// UTF-16BE (used by QDataStream QString serialization!)
				QString utf16be;
				utf16be.reserve(raw.size() / 2);
				for (int i = 0; i + 1 < raw.size(); i += 2)
				{
					const quint16 ch = (static_cast<quint16>(static_cast<unsigned char>(raw[i])) << 8) |
						static_cast<quint16>(static_cast<unsigned char>(raw[i + 1]));
					utf16be.append(QChar(ch));
				}
				scanText(utf16be);
			}
		}

		// 2c. Try QDataStream of QStringList / QList<QByteArray>
		if (result.isEmpty())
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
			QList<QByteArray> baList;
			ds >> baList;
			if (ds.status() == QDataStream::Ok && !baList.isEmpty())
			{
				for (const QByteArray &ba : baList)
				{
					if (ba.size() == 20)
					{
						unsigned char buf[20];
						std::memcpy(buf, ba.constData(), 20);
						appendUniqueValid(result, seen, resolveGuidToAbsoluteFile(Unigine::UGUID(buf)));
					}
					else
					{
						appendUniqueValid(result, seen, resolveUnigineOrLocalPath(QString::fromUtf8(ba)));
					}
				}
			}
		}

		// 2c. Try raw binary 20-byte UGUID array (with optional 0/4/8-byte header)
		if (result.isEmpty() && raw.size() >= 20)
		{
			for (int headerSize : {0, 4, 8})
			{
				if (raw.size() >= headerSize + 20 && ((raw.size() - headerSize) % 20 == 0))
				{
					for (int off = headerSize; off + 20 <= raw.size(); off += 20)
					{
						unsigned char buf[20];
						std::memcpy(buf, raw.constData() + off, 20);
						appendUniqueValid(result, seen, resolveGuidToAbsoluteFile(Unigine::UGUID(buf)));
					}
					if (!result.isEmpty())
						break;
				}
			}
		}
	};

	// Prefer .assets and .runtimes first (most specific), then .list
	for (const QString &fmt : allFormats)
	{
		if (fmt.startsWith(kUnigineAssetsPrefix) || fmt == QStringLiteral("application/unigine.assets.list"))
		{
			hasUnigineAssets = true;
			if (fmt.endsWith(QStringLiteral(".assets")) || fmt.endsWith(QStringLiteral(".runtimes")))
				scanPayload(mime->data(fmt));
		}
	}
	if (result.isEmpty() && hasUnigineAssets)
	{
		for (const QString &fmt : allFormats)
		{
			if (fmt == QStringLiteral("application/unigine.assets.list"))
				scanPayload(mime->data(fmt));
		}
	}

	// 2d. Selection fallback when dragging from Asset Browser
	if (result.isEmpty() && hasUnigineAssets)
	{
		auto resolveSelector = [&](const UnigineEditor::SelectorGUIDs *sel) {
			if (!sel || sel->empty())
				return;
			for (const Unigine::UGUID &guid : sel->getGUIDs())
				appendUniqueValid(result, seen, resolveGuidToAbsoluteFile(guid));
		};
		resolveSelector(UnigineEditor::Selection::getSelectorRuntimes());
		resolveSelector(UnigineEditor::Selection::getSelectorProperties());
		resolveSelector(UnigineEditor::Selection::getSelectorMaterials());
	}

	// 3. Plain text fallback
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

	if (mime->hasFormat(QString::fromLatin1(kNodeTypeMimeFormat)) ||
		mime->hasFormat(QString::fromLatin1(kVariableMimeFormat)) ||
		mime->hasFormat(QString::fromLatin1(kFunctionMimeFormat)) ||
		mime->hasFormat(QString::fromLatin1(kEventDispatcherMimeFormat)))
	{
		return true;
	}

	for (const QString &fmt : mime->formats())
	{
		if (fmt.startsWith(kUnigineAssetsPrefix) || fmt == QStringLiteral("application/unigine.assets.list"))
			return true;
	}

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

	// 1. Node or variable dragged from our left panels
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
	if (mime->hasFormat(QString::fromLatin1(kVariableMimeFormat)))
	{
		const QString varId = QString::fromUtf8(mime->data(QString::fromLatin1(kVariableMimeFormat)));
		if (!varId.isEmpty())
		{
			Q_EMIT variableDropped(varId, scenePos);
			event->acceptProposedAction();
			return;
		}
	}
	if (mime->hasFormat(QString::fromLatin1(kFunctionMimeFormat)))
	{
		const QString graphId = QString::fromUtf8(mime->data(QString::fromLatin1(kFunctionMimeFormat)));
		if (!graphId.isEmpty())
		{
			Q_EMIT functionDropped(graphId, scenePos);
			event->acceptProposedAction();
			return;
		}
	}
	if (mime->hasFormat(QString::fromLatin1(kEventDispatcherMimeFormat)))
	{
		const QString dispId = QString::fromUtf8(mime->data(QString::fromLatin1(kEventDispatcherMimeFormat)));
		if (!dispId.isEmpty())
		{
			Q_EMIT eventDispatcherDropped(dispId, scenePos);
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

	// Log MIME formats and payload sizes/hex prefix for diagnostics
	Unigine::Log::message("[LogicGraph] Drop unresolved: dataDir='%s', extractedPaths=%d (%s)\n",
		getResolvedDataDir().toUtf8().constData(),
		static_cast<int>(paths.size()),
		paths.join(QStringLiteral("; ")).toUtf8().constData());
	for (const QString &fmt : mime->formats())
	{
		const QByteArray d = mime->data(fmt);
		const QByteArray preview = d.left(64).toHex(' ');
		Unigine::Log::message("[LogicGraph] Drop debug format='%s' size=%d hex='%s'\n",
			fmt.toUtf8().constData(), static_cast<int>(d.size()), preview.constData());
	}

	QtNodes::GraphicsView::dropEvent(event);
}

void LogicGraphView::keyPressEvent(QKeyEvent *event)
{
	if (auto *focusItem = scene() ? scene()->focusItem() : nullptr)
	{
		if (qgraphicsitem_cast<QGraphicsProxyWidget *>(focusItem))
		{
			QtNodes::GraphicsView::keyPressEvent(event);
			return;
		}
	}

	if (event && (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace))
	{
		Q_EMIT deleteSelectionRequested();
		event->accept();
		return;
	}

	QtNodes::GraphicsView::keyPressEvent(event);
}

void LogicGraphView::mousePressEvent(QMouseEvent *event)
{
	Q_EMIT dragGestureBoundary();
	QtNodes::GraphicsView::mousePressEvent(event);
}

void LogicGraphView::mouseReleaseEvent(QMouseEvent *event)
{
	QtNodes::NodeId draftNodeId = QtNodes::InvalidNodeId;
	QtNodes::PortType draftPortType = QtNodes::PortType::None;
	QtNodes::PortIndex draftPortIndex = QtNodes::InvalidPortIndex;
	size_t connCountBefore = 0;
	bool hadDraft = false;

	auto *basicScene = dynamic_cast<QtNodes::BasicGraphicsScene *>(scene());
	if (event && event->button() == Qt::LeftButton && basicScene)
	{
		for (QGraphicsItem *item : basicScene->items())
		{
			if (auto *cgo = qgraphicsitem_cast<QtNodes::ConnectionGraphicsObject *>(item))
			{
				const QtNodes::PortType reqPort = cgo->connectionState().requiredPort();
				if (reqPort != QtNodes::PortType::None)
				{
					const QtNodes::ConnectionId cid = cgo->connectionId();
					if (reqPort == QtNodes::PortType::In && cid.outNodeId != QtNodes::InvalidNodeId)
					{
						draftNodeId = cid.outNodeId;
						draftPortType = QtNodes::PortType::Out;
						draftPortIndex = cid.outPortIndex;
						hadDraft = true;
					}
					else if (reqPort == QtNodes::PortType::Out && cid.inNodeId != QtNodes::InvalidNodeId)
					{
						draftNodeId = cid.inNodeId;
						draftPortType = QtNodes::PortType::In;
						draftPortIndex = cid.inPortIndex;
						hadDraft = true;
					}
					break;
				}
			}
		}

		if (hadDraft)
		{
			for (QtNodes::NodeId id : basicScene->graphModel().allNodeIds())
				connCountBefore += basicScene->graphModel().allConnectionIds(id).size();
		}
	}

	QtNodes::GraphicsView::mouseReleaseEvent(event);

	if (hadDraft && event && basicScene)
	{
		size_t connCountAfter = 0;
		for (QtNodes::NodeId id : basicScene->graphModel().allNodeIds())
			connCountAfter += basicScene->graphModel().allConnectionIds(id).size();

		const QPointF scenePos = mapToScene(event->pos());
		const QPoint globalPos = event->globalPosition().toPoint();
		if (connCountAfter == connCountBefore &&
			QtNodes::locateNodeAt(scenePos, *basicScene, transform()) == nullptr)
		{
			QTimer::singleShot(0, this, [this, draftNodeId, draftPortType, draftPortIndex, scenePos, globalPos]() {
				Q_EMIT draftConnectionDroppedOnCanvas(draftNodeId, draftPortType, draftPortIndex, scenePos, globalPos);
			});
		}
	}

	Q_EMIT dragGestureBoundary();
}

void LogicGraphView::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (event && event->button() == Qt::LeftButton)
	{
		if (auto *basicScene = dynamic_cast<QtNodes::BasicGraphicsScene *>(scene()))
		{
			const QPointF scenePos = mapToScene(event->pos());
			if (QtNodes::locateNodeAt(scenePos, *basicScene, transform()) == nullptr)
			{
				for (QGraphicsItem *item : basicScene->items(scenePos))
				{
					if (auto *cgo = qgraphicsitem_cast<QtNodes::ConnectionGraphicsObject *>(item))
					{
						if (cgo->connectionState().requiredPort() == QtNodes::PortType::None &&
							cgo->shape().contains(cgo->mapFromScene(scenePos)))
						{
							Q_EMIT connectionDoubleClicked(cgo->connectionId(), scenePos);
							event->accept();
							return;
						}
					}
				}
			}
		}
	}
	QtNodes::GraphicsView::mouseDoubleClickEvent(event);
}

void LogicGraphView::contextMenuEvent(QContextMenuEvent *event)
{
	if (!event)
		return;

	const QPointF scenePos = mapToScene(event->pos());
	QGraphicsItem *hitItem = nullptr;
	for (QGraphicsItem *item : items(event->pos()))
	{
		if (qgraphicsitem_cast<QtNodes::NodeGraphicsObject *>(item) ||
			qgraphicsitem_cast<Editor::CommentBoxGraphicsItem *>(item))
		{
			hitItem = item;
			break;
		}
		if (auto *cgo = qgraphicsitem_cast<QtNodes::ConnectionGraphicsObject *>(item))
		{
			if (cgo->connectionState().requiredPort() == QtNodes::PortType::None)
			{
				hitItem = item;
				break;
			}
		}
	}

	if (hitItem)
	{
		if (!hitItem->isSelected())
		{
			if (!(event->modifiers() & Qt::ControlModifier) && scene())
				scene()->clearSelection();
			hitItem->setSelected(true);
		}
		Q_EMIT selectionContextMenuRequested(scenePos, event->globalPos());
		event->accept();
		return;
	}

	if (auto *sc = nodeScene())
	{
		if (QMenu *menu = sc->createSceneMenu(scenePos))
			menu->exec(event->globalPos());
		event->accept();
	}
}

} // namespace LogicGraph
