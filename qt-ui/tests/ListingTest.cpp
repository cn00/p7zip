#include "../ArchiveListing.h"

#include <QtTest>

class ListingTest : public QObject
{
  Q_OBJECT
private slots:
  void parsesEntries();
  void normalizesWindowsPaths();
  void ignoresArchiveHeader();
};

void ListingTest::parsesEntries()
{
  const QString output = QStringLiteral(
      "Path = archive.7z\n----------\n"
      "Path = folder\nFolder = +\nModified = 2024-01-02\n\n"
      "Path = folder/a = b.txt\nSize = 12\nAttributes = A\n\n"
      "Path = empty\nAttributes = D\n");
  const QList<ArchiveEntry> entries = parseArchiveListing(output);
  QCOMPARE(entries.size(), 3);
  QCOMPARE(entries[0].path, QStringLiteral("folder"));
  QVERIFY(entries[0].directory);
  QCOMPARE(entries[1].path, QStringLiteral("folder/a = b.txt"));
  QCOMPARE(entries[1].size, QStringLiteral("12"));
  QVERIFY(!entries[1].directory);
  QVERIFY(entries[2].directory);
}

void ListingTest::ignoresArchiveHeader()
{
  QVERIFY(parseArchiveListing(QStringLiteral("Path = archive.7z\n")).isEmpty());
}

void ListingTest::normalizesWindowsPaths()
{
  const QList<ArchiveEntry> entries = parseArchiveListing(QStringLiteral(
      "Path = C:\\archive.7z\n----------\nPath = folder\\nested\\file.txt\nSize = 4\n"));
  QCOMPARE(entries.size(), 1);
  QCOMPARE(entries.first().path, QStringLiteral("folder/nested/file.txt"));
}

QTEST_APPLESS_MAIN(ListingTest)
#include "ListingTest.moc"