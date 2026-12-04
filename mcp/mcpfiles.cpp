#include "mcpfiles.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

QString McpFileSandbox::defaultRoot()
{
    QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (docs.isEmpty()) docs = QDir::homePath();
    return QDir(docs).filePath("SavvyCAN");
}

QString McpFileSandbox::canonicalRoot(QString *error) const
{
    if (mRoot.isEmpty())
    {
        *error = "No folder is set for agent file access (Preferences > AI Agent Access).";
        return QString();
    }
    const QString canon = QFileInfo(mRoot).canonicalFilePath();
    if (canon.isEmpty() || !QFileInfo(canon).isDir())
    {
        *error = QString("The agent file folder %1 does not exist. The user can change it in "
                         "Preferences > AI Agent Access.").arg(QDir::toNativeSeparators(mRoot));
        return QString();
    }
    return canon;
}

bool McpFileSandbox::isInside(const QString &path, const QString &root)
{
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    if (path.compare(root, cs) == 0) return true;
    const QString prefix = root.endsWith('/') ? root : root + '/';
    return path.startsWith(prefix, cs);
}

bool McpFileSandbox::resolve(const QString &path, Mode mode, QString *absolute, QString *error) const
{
    const QString root = canonicalRoot(error);
    if (root.isEmpty()) return false;

    QString rel = path.trimmed();
    rel.replace('\\', '/');
    if (rel.isEmpty() || rel == ".")
    {
        if (mode != ExistingFolder)
        {
            *error = "No file name given";
            return false;
        }
        *absolute = root;
        return true;
    }

    //absolute paths are fine if they point inside the folder (agents often echo back what they listed)
    const QString joined = QDir::isAbsolutePath(rel) ? QDir::cleanPath(rel) : QDir::cleanPath(root + '/' + rel);
    const QString outside = QString("%1 is outside the folder agents may use (%2).")
                                .arg(path, QDir::toNativeSeparators(root));

    if (!isInside(joined, root))
    {
        *error = outside;
        return false;
    }

    const QFileInfo info(joined);
    if (mode == ExistingFile || mode == ExistingFolder)
    {
        if (!info.exists())
        {
            *error = QString("%1 does not exist").arg(display(joined));
            return false;
        }
        if (mode == ExistingFile && !info.isFile())
        {
            *error = QString("%1 is not a file").arg(display(joined));
            return false;
        }
        if (mode == ExistingFolder && !info.isDir())
        {
            *error = QString("%1 is not a folder").arg(display(joined));
            return false;
        }
        //a link inside the folder may point anywhere
        const QString canon = info.canonicalFilePath();
        if (!isInside(canon, root))
        {
            *error = outside;
            return false;
        }
        *absolute = canon;
        return true;
    }

    //NewFile: the folder it goes in must exist and really be inside
    const QString dir = QFileInfo(info.absolutePath()).canonicalFilePath();
    if (dir.isEmpty())
    {
        *error = QString("The folder for %1 does not exist").arg(display(joined));
        return false;
    }
    if (!isInside(dir, root))
    {
        *error = outside;
        return false;
    }
    if (info.isDir())
    {
        *error = QString("%1 is a folder").arg(display(joined));
        return false;
    }
    if (info.isSymLink() && !isInside(info.canonicalFilePath(), root))
    {
        *error = outside;
        return false;
    }
    *absolute = dir + '/' + info.fileName();
    return true;
}

QString McpFileSandbox::display(const QString &absolute) const
{
    const QString root = QFileInfo(mRoot).canonicalFilePath();
    if (root.isEmpty()) return absolute;
    const QString rel = QDir(root).relativeFilePath(absolute);
    return rel.isEmpty() ? QString(".") : rel;
}
