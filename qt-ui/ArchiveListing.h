#ifndef ARCHIVE_LISTING_H
#define ARCHIVE_LISTING_H

#include <QList>
#include <QString>

struct ArchiveEntry
{
  QString path;
  QString size;
  QString modified;
  bool directory = false;
};

QList<ArchiveEntry> parseArchiveListing(const QString &output);

#endif