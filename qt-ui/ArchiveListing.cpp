#include "ArchiveListing.h"

#include <QStringList>

QList<ArchiveEntry> parseArchiveListing(const QString &output)
{
  QList<ArchiveEntry> entries;
  ArchiveEntry entry;
  bool inEntries = false;
  const QStringList lines = output.split(QLatin1Char('\n'));
  for (const QString &rawLine : lines)
  {
    QString line = rawLine;
    if (line.endsWith(QLatin1Char('\r')))
      line.chop(1);
    if (!inEntries)
    {
      if (line == QLatin1String("----------"))
        inEntries = true;
      continue;
    }
    if (line.isEmpty())
    {
      if (!entry.path.isEmpty())
        entries.append(entry);
      entry = ArchiveEntry();
      continue;
    }
    const int separator = line.indexOf(QLatin1String(" = "));
    if (separator < 0)
      continue;
    const QString key = line.left(separator);
    const QString value = line.mid(separator + 3);
    if (key == QLatin1String("Path"))
      entry.path = QString(value).replace(QLatin1Char('\\'), QLatin1Char('/'));
    else if (key == QLatin1String("Folder"))
      entry.directory = (value == QLatin1String("+"));
    else if (key == QLatin1String("Attributes") && value.startsWith(QLatin1Char('D')))
      entry.directory = true;
    else if (key == QLatin1String("Size"))
      entry.size = value;
    else if (key == QLatin1String("Modified"))
      entry.modified = value;
  }
  if (!entry.path.isEmpty())
    entries.append(entry);
  return entries;
}