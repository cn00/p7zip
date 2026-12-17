#include <QtWidgets>
#include <QtTest>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QElapsedTimer>

#define private public
#define main p7zipApplicationMain
#include "../main.cpp"
#undef main
#undef private

class PreviewTestWindow : public MainWindow
{
public:
  QByteArray previewContent;
  QString previewName;
  QString previewFilePath;
  int previewCount = 0;

private:
  void showPreview() override
  {
    QFile file(previewFile.fileName());
    if (file.open(QIODevice::ReadOnly))
      previewContent = file.readAll();
    previewFilePath = file.fileName();
    previewName = QFileInfo(file.fileName()).fileName();
    ++previewCount;
  }
};

class ProgressObserver : public QObject
{
public:
  QElapsedTimer elapsed;
  qint64 shownAfter = -1;

protected:
  bool eventFilter(QObject *watched, QEvent *event) override
  {
    if (event->type() == QEvent::Show && qobject_cast<QProgressDialog *>(watched) && shownAfter < 0)
      shownAfter = elapsed.elapsed();
    return false;
  }
};

class GuiTest : public QObject
{
  Q_OBJECT
private slots:
  void selectionOnDrag();
  void openArguments();
  void dropWorkflow();
  void archiveWorkflow();
};

void GuiTest::openArguments()
{
  QCOMPARE(archiveFromArguments(QStringList() << QStringLiteral("p7zip-gui")
      << QStringLiteral("-psn_0_123") << QStringLiteral("/tmp/test archive.7z")),
      QStringLiteral("/tmp/test archive.7z"));
  QVERIFY(archiveFromArguments(QStringList() << QStringLiteral("p7zip-gui")
      << QStringLiteral("-psn_0_123")).isEmpty());
}

void GuiTest::selectionOnDrag()
{
  ArchiveTable table;
  table.setColumnCount(1);
  table.setRowCount(3);
  table.setSelectionBehavior(QAbstractItemView::SelectRows);
  table.setSelectionMode(QAbstractItemView::ExtendedSelection);
  table.setDragEnabled(true);
  for (int row = 0; row < 3; ++row)
    table.setItem(row, 0, new QTableWidgetItem(QString::number(row)));
  table.show();
  QCoreApplication::processEvents();
  table.selectionModel()->select(table.model()->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
  table.selectionModel()->select(table.model()->index(1, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
  QModelIndexList draggedRows;
  int dragCalls = 0;
  int selectionDuringDrag = 0;
  table.startArchiveDrag = [&] {
    ++dragCalls;
    draggedRows = table.selectionModel()->selectedRows();
    const QPoint other = table.visualItemRect(table.item(2, 0)).center();
    QTest::mouseClick(table.viewport(), Qt::LeftButton, Qt::NoModifier, other);
    selectionDuringDrag = table.selectionModel()->selectedRows().size();
  };
  const QPoint start = table.visualItemRect(table.item(1, 0)).center();
  const QPoint end = start + QPoint(QApplication::startDragDistance() + 5, 0);
  QTest::mousePress(table.viewport(), Qt::LeftButton, Qt::NoModifier, start);
  QMouseEvent move(QEvent::MouseMove, end, table.viewport()->mapToGlobal(end),
      Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
  QCoreApplication::sendEvent(table.viewport(), &move);
  QCoreApplication::sendEvent(table.viewport(), &move);
  QTest::mouseRelease(table.viewport(), Qt::LeftButton, Qt::NoModifier, end);
  QCOMPARE(dragCalls, 1);
  QCOMPARE(draggedRows.size(), 2);
  QCOMPARE(selectionDuringDrag, 2);
  QCOMPARE(table.selectionModel()->selectedRows().size(), 2);
  const QPoint other = table.visualItemRect(table.item(2, 0)).center();
  QTest::mouseClick(table.viewport(), Qt::LeftButton, Qt::NoModifier, other);
  QCOMPARE(table.selectionModel()->selectedRows().size(), 1);
  QCOMPARE(table.selectionModel()->selectedRows().first().row(), 2);
  const QPoint otherEnd = other + QPoint(QApplication::startDragDistance() + 5, 0);
  QTest::mousePress(table.viewport(), Qt::LeftButton, Qt::NoModifier, other);
  QMouseEvent nextMove(QEvent::MouseMove, otherEnd, table.viewport()->mapToGlobal(otherEnd),
      Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
  QCoreApplication::sendEvent(table.viewport(), &nextMove);
  QCoreApplication::sendEvent(table.viewport(), &nextMove);
  QTest::mouseRelease(table.viewport(), Qt::LeftButton, Qt::NoModifier, otherEnd);
  QCOMPARE(dragCalls, 2);
  QCOMPARE(draggedRows.size(), 1);
  QCOMPARE(draggedRows.first().row(), 2);
  QCOMPARE(selectionDuringDrag, 1);
}

void GuiTest::dropWorkflow()
{
  QString engine = qEnvironmentVariable("P7ZIP_TEST_ENGINE");
  if (engine.isEmpty())
    engine = QStandardPaths::findExecutable(QStringLiteral("7zz"));
  if (engine.isEmpty())
    engine = QStandardPaths::findExecutable(QStringLiteral("7z"));
  if (engine.isEmpty())
    QSKIP("No 7zz or 7z executable available");

  QTemporaryDir temporary;
  QVERIFY(temporary.isValid());
  QDir base(temporary.path());
  QVERIFY(base.mkpath(QStringLiteral("source/nested")));
  QVERIFY(base.mkpath(QStringLiteral("first")));
  QVERIFY(base.mkpath(QStringLiteral("second")));
  QFile existing(base.filePath(QStringLiteral("source/nested/existing.txt")));
  QVERIFY(existing.open(QIODevice::WriteOnly));
  QCOMPARE(existing.write("existing"), qint64(8));
  existing.close();
  QFile first(base.filePath(QStringLiteral("first/one.txt")));
  QVERIFY(first.open(QIODevice::WriteOnly));
  QCOMPARE(first.write("one"), qint64(3));
  first.close();
  QFile second(base.filePath(QStringLiteral("second/two.txt")));
  QVERIFY(second.open(QIODevice::WriteOnly));
  QCOMPARE(second.write("two"), qint64(3));
  second.close();
  const QString archive = base.filePath(QStringLiteral("archive.7z"));
  QProcess create;
  create.setWorkingDirectory(base.filePath(QStringLiteral("source")));
  create.start(engine, QStringList() << QStringLiteral("a") << QStringLiteral("--") << archive << QStringLiteral("nested"));
  QVERIFY(create.waitForFinished(30000));
  QCOMPARE(create.exitCode(), 0);

  QCoreApplication::setOrganizationName(QStringLiteral("p7zip-test"));
  QCoreApplication::setApplicationName(QStringLiteral("p7zip-gui-test"));
  QSettings().setValue(QStringLiteral("engine"), engine);
  PreviewTestWindow window;
  window.show();
  QMimeData unsupportedMime;
  unsupportedMime.setUrls(QList<QUrl>() << QUrl::fromLocalFile(first.fileName()));
  QVERIFY(!window.acceptsDrop(&unsupportedMime, nullptr));
  QMimeData archiveMime;
  archiveMime.setUrls(QList<QUrl>() << QUrl::fromLocalFile(archive));
  QDragEnterEvent moveOnly(QPoint(10, 10), Qt::MoveAction, &archiveMime, Qt::LeftButton, Qt::NoModifier);
  QCoreApplication::sendEvent(&window, &moveOnly);
  QVERIFY(!moveOnly.isAccepted());
  QDragEnterEvent enterArchive(QPoint(10, 10), Qt::CopyAction, &archiveMime, Qt::LeftButton, Qt::NoModifier);
  QCoreApplication::sendEvent(&window, &enterArchive);
  QVERIFY(enterArchive.isAccepted());
  QDropEvent openDrop(QPointF(10, 10), Qt::CopyAction, &archiveMime, Qt::LeftButton, Qt::NoModifier);
  QCoreApplication::sendEvent(&window, &openDrop);
  QVERIFY(openDrop.isAccepted());
  QTRY_COMPARE_WITH_TIMEOUT(window.archivePath, archive, 30000);
  QTRY_COMPARE_WITH_TIMEOUT(window.operation, MainWindow::None, 30000);
  QVERIFY(window.folders.contains(QStringLiteral("nested")));
  window.tree->setCurrentItem(window.folders.value(QStringLiteral("nested")));

  QMimeData filesMime;
  filesMime.setUrls(QList<QUrl>() << QUrl::fromLocalFile(first.fileName()) << QUrl::fromLocalFile(second.fileName()));
  QDragEnterEvent enterFiles(QPoint(10, 10), Qt::CopyAction | Qt::MoveAction, &filesMime, Qt::LeftButton, Qt::NoModifier);
  enterFiles.setDropAction(Qt::MoveAction);
  QCoreApplication::sendEvent(window.table->viewport(), &enterFiles);
  QVERIFY(enterFiles.isAccepted());
  QCOMPARE(enterFiles.dropAction(), Qt::CopyAction);
  QDropEvent addDrop(QPointF(10, 10), Qt::CopyAction | Qt::MoveAction, &filesMime, Qt::LeftButton, Qt::NoModifier);
  addDrop.setDropAction(Qt::MoveAction);
  QCoreApplication::sendEvent(window.table->viewport(), &addDrop);
  QVERIFY(addDrop.isAccepted());
  QCOMPARE(addDrop.dropAction(), Qt::CopyAction);
  QTRY_COMPARE_WITH_TIMEOUT(window.operation, MainWindow::None, 30000);
  QCOMPARE(window.tree->currentItem()->data(0, Qt::UserRole).toString(), QStringLiteral("nested"));
  QCOMPARE(window.table->rowCount(), 3);
  QVERIFY(window.pendingDropDirectory.isNull());
  QProcess contents;
  contents.start(engine, QStringList() << QStringLiteral("x") << QStringLiteral("-so") << QStringLiteral("-spd")
      << QStringLiteral("--") << archive << QStringLiteral("nested/one.txt"));
  QVERIFY(contents.waitForFinished(30000));
  QCOMPARE(contents.exitCode(), 0);
  QCOMPARE(contents.readAllStandardOutput(), QByteArray("one"));
  QVERIFY(QFileInfo::exists(first.fileName()));
  QVERIFY(QFileInfo::exists(second.fileName()));

  QVERIFY(first.open(QIODevice::WriteOnly | QIODevice::Truncate));
  QCOMPARE(first.write("updated"), qint64(7));
  first.close();
  QTimer::singleShot(0, [&] {
    QMessageBox *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    for (QAbstractButton *button : dialog->buttons())
      if (button->text() == QStringLiteral("Skip"))
        button->click();
  });
  window.addDroppedFiles(QStringList() << first.fileName());
  QCOMPARE(window.operation, MainWindow::None);
  QVERIFY(window.pendingDropDirectory.isNull());
  contents.start(engine, QStringList() << QStringLiteral("x") << QStringLiteral("-so") << QStringLiteral("-spd")
      << QStringLiteral("--") << archive << QStringLiteral("nested/one.txt"));
  QVERIFY(contents.waitForFinished(30000));
  QCOMPARE(contents.readAllStandardOutput(), QByteArray("one"));
  QTimer::singleShot(0, [&] {
    QMessageBox *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    for (QAbstractButton *button : dialog->buttons())
      if (button->text() == QStringLiteral("Cancel"))
        button->click();
  });
  window.addDroppedFiles(QStringList() << first.fileName());
  QCOMPARE(window.operation, MainWindow::None);
  QVERIFY(window.pendingDropDirectory.isNull());
  QTimer::singleShot(0, [&] {
    QMessageBox *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    for (QAbstractButton *button : dialog->buttons())
      if (button->text() == QStringLiteral("Overwrite"))
        button->click();
  });
  window.addDroppedFiles(QStringList() << first.fileName());
  QTRY_COMPARE_WITH_TIMEOUT(window.operation, MainWindow::None, 30000);
  QVERIFY(window.pendingDropDirectory.isNull());
  contents.start(engine, QStringList() << QStringLiteral("x") << QStringLiteral("-so") << QStringLiteral("-spd")
      << QStringLiteral("--") << archive << QStringLiteral("nested/one.txt"));
  QVERIFY(contents.waitForFinished(30000));
  QCOMPARE(contents.exitCode(), 0);
  QCOMPARE(contents.readAllStandardOutput(), QByteArray("updated"));
  QSettings().clear();
}

void GuiTest::archiveWorkflow()
{
  QVERIFY(!QIcon(QStringLiteral(":/icons/7zip.png")).isNull());
  QString engine = qEnvironmentVariable("P7ZIP_TEST_ENGINE");
  if (engine.isEmpty())
    engine = QStandardPaths::findExecutable(QStringLiteral("7zz"));
  if (engine.isEmpty())
    engine = QStandardPaths::findExecutable(QStringLiteral("7z"));
  if (engine.isEmpty())
    QSKIP("No 7zz or 7z executable available");

  QTemporaryDir temporary;
  QVERIFY(temporary.isValid());
  QDir base(temporary.path());
  QVERIFY(base.mkpath(QStringLiteral("input/nested")));
  QFile file(base.filePath(QStringLiteral("input/nested/example.txt")));
  QVERIFY(file.open(QIODevice::WriteOnly));
  QCOMPARE(file.write("test content"), qint64(12));
  file.close();

  QCoreApplication::setOrganizationName(QStringLiteral("p7zip-test"));
  QCoreApplication::setApplicationName(QStringLiteral("p7zip-gui-test"));
  QSettings().setValue(QStringLiteral("engine"), engine);
  PreviewTestWindow window;
  QCOMPARE(window.centralWidget()->layout()->count(), 1);
  const QString archive = base.filePath(QStringLiteral("archive.7z"));
  window.pendingArchive = archive;
  window.start(MainWindow::Creating, QStringList() << QStringLiteral("a") << QStringLiteral("-bd")
      << QStringLiteral("-sccUTF-8") << QStringLiteral("--") << archive << QStringLiteral("input"), temporary.path());
  QTRY_VERIFY_WITH_TIMEOUT(window.operation == MainWindow::None, 30000);
  QCOMPARE(window.archivePath, archive);
  QCOMPARE(window.windowTitle(), QDir::toNativeSeparators(archive) + QStringLiteral(" - p7zip"));
  FileOpenRouter router(&window);
  QApplication::instance()->installEventFilter(&router);
  const QString secondArchive = base.filePath(QStringLiteral("second.7z"));
  QVERIFY(QFile::copy(archive, secondArchive));
  window.openArchivePath(archive);
  QFileOpenEvent openEvent(secondArchive);
  QVERIFY(QCoreApplication::sendEvent(QApplication::instance(), &openEvent));
  QTRY_COMPARE_WITH_TIMEOUT(window.archivePath, secondArchive, 30000);
  QTRY_COMPARE_WITH_TIMEOUT(window.operation, MainWindow::None, 30000);
  window.openArchivePath(archive);
  QTRY_COMPARE_WITH_TIMEOUT(window.archivePath, archive, 30000);
  QTRY_COMPARE_WITH_TIMEOUT(window.operation, MainWindow::None, 30000);
  QCOMPARE(window.archivePath, archive);
  QApplication::instance()->removeEventFilter(&router);
  QVERIFY(window.folders.contains(QStringLiteral("input/nested")));
  window.tree->setCurrentItem(window.folders.value(QStringLiteral("input/nested")));
  QCOMPARE(window.table->rowCount(), 1);
  QCOMPARE(window.table->item(0, 0)->text(), QStringLiteral("example.txt"));
  window.show();
  window.table->selectRow(0);
  window.table->setFocus();
  QTest::keyClick(window.table, Qt::Key_Space);
  QTRY_COMPARE_WITH_TIMEOUT(window.previewCount, 1, 30000);
  QCOMPARE(window.previewContent, QByteArray("test content"));
  QCOMPARE(window.previewName, QStringLiteral("example.txt"));
  QVERIFY(!QFileInfo::exists(window.previewFilePath));
  const QStringList selected = window.selectedArchivePaths();
  QCOMPARE(selected, QStringList() << QStringLiteral("input/nested/example.txt"));
  ProgressObserver observer;
  QApplication::instance()->installEventFilter(&observer);
  observer.elapsed.start();
  bool reentrantAttempted = false;
  QStringList reentrantFiles;
  const int previousDirectories = window.dragDirectories.size();
  QTimer::singleShot(0, [&] {
    reentrantAttempted = true;
    reentrantFiles = window.prepareDragFiles(selected);
  });
  const QStringList draggedFiles = window.prepareDragFiles(selected);
  QApplication::instance()->removeEventFilter(&observer);
  QVERIFY(observer.shownAfter < 0 || observer.shownAfter >= 450);
  QVERIFY(reentrantAttempted);
  QVERIFY(reentrantFiles.isEmpty());
  QCOMPARE(window.dragDirectories.size(), previousDirectories + 1);
  QCOMPARE(draggedFiles.size(), 1);
  QFile draggedFile(draggedFiles.first());
  QVERIFY(draggedFile.open(QIODevice::ReadOnly));
  QCOMPARE(draggedFile.readAll(), QByteArray("test content"));
  draggedFile.close();
  window.tree->setCurrentItem(window.folders.value(QString()));
  QCOMPARE(window.table->rowCount(), 1);
  window.table->selectRow(0);
  const QStringList draggedFolders = window.prepareDragFiles(window.selectedArchivePaths());
  QCOMPARE(draggedFolders.size(), 1);
  QVERIFY(QFileInfo(draggedFolders.first() + QStringLiteral("/nested/example.txt")).isFile());
  QTest::keyClick(window.table, Qt::Key_Space);
  QCOMPARE(window.previewCount, 1);
  QCOMPARE(window.operation, MainWindow::None);

  QVERIFY(base.mkdir(QStringLiteral("output")));
  const QString destination = base.filePath(QStringLiteral("output"));
  window.pendingOutput = destination;
  window.start(MainWindow::Extracting, QStringList() << QStringLiteral("x") << QStringLiteral("-bd")
      << QStringLiteral("-sccUTF-8") << QStringLiteral("-aos")
      << (QStringLiteral("-o") + destination) << QStringLiteral("--") << archive);
  QTRY_VERIFY_WITH_TIMEOUT(window.operation == MainWindow::None, 30000);
  QFile extracted(base.filePath(QStringLiteral("output/input/nested/example.txt")));
  QVERIFY(extracted.open(QIODevice::ReadOnly));
  QCOMPARE(extracted.readAll(), QByteArray("test content"));
  extracted.close();
  QVERIFY(extracted.open(QIODevice::WriteOnly | QIODevice::Truncate));
  QCOMPARE(extracted.write("keep"), qint64(4));
  extracted.close();
  window.start(MainWindow::Extracting, QStringList() << QStringLiteral("x") << QStringLiteral("-bd")
      << QStringLiteral("-sccUTF-8") << QStringLiteral("-aos")
      << (QStringLiteral("-o") + destination) << QStringLiteral("--") << archive);
  QTRY_VERIFY_WITH_TIMEOUT(window.operation == MainWindow::None, 30000);
  QVERIFY(extracted.open(QIODevice::ReadOnly));
  QCOMPARE(extracted.readAll(), QByteArray("keep"));

  QFile added(base.filePath(QStringLiteral("added.txt")));
  QVERIFY(added.open(QIODevice::WriteOnly));
  QCOMPARE(added.write("first"), qint64(5));
  added.close();
  QTimer::singleShot(0, [&] {
    QMessageBox *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    for (QAbstractButton *button : dialog->buttons())
      if (button->text() == QStringLiteral("Skip"))
        button->click();
  });
  window.addPaths(QStringList() << base.filePath(QStringLiteral("input")) << added.fileName());
  QTRY_VERIFY_WITH_TIMEOUT(window.operation == MainWindow::None && window.table->rowCount() == 2, 30000);
  QVERIFY(window.folders.contains(QStringLiteral("input/nested")));
  QVERIFY(window.archiveEntries.size() > 1);
  window.table->clearSelection();
  window.table->selectionModel()->select(window.table->model()->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
  window.table->selectionModel()->select(window.table->model()->index(1, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
  const QStringList draggedItems = window.prepareDragFiles(window.selectedArchivePaths());
  QCOMPARE(draggedItems.size(), 2);
  QVERIFY(QFileInfo(draggedItems.first()).exists());
  QVERIFY(QFileInfo(draggedItems.last()).exists());
  QTableWidgetItem *unsafe = window.table->item(1, 0);
  const QVariant originalPath = unsafe->data(Qt::UserRole + 1);
  unsafe->setData(Qt::UserRole + 1, QStringLiteral("../outside"));
  QVERIFY(window.selectedArchivePaths().isEmpty());
  unsafe->setData(Qt::UserRole + 1, originalPath);

  QVERIFY(added.open(QIODevice::WriteOnly | QIODevice::Truncate));
  QCOMPARE(added.write("second"), qint64(6));
  QVERIFY(added.setFileTime(QDateTime::currentDateTime().addSecs(60), QFileDevice::FileModificationTime));
  added.close();
  QTimer::singleShot(0, [&] {
    QMessageBox *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    for (QAbstractButton *button : dialog->buttons())
      if (button->text() == QStringLiteral("Cancel"))
        button->click();
  });
  window.addPaths(QStringList() << added.fileName());
  QCOMPARE(window.operation, MainWindow::None);
  QProcess contents;
  contents.start(engine, QStringList() << QStringLiteral("x") << QStringLiteral("-so") << QStringLiteral("--") << archive << QStringLiteral("added.txt"));
  QVERIFY(contents.waitForFinished(30000));
  QCOMPARE(contents.exitCode(), 0);
  QCOMPARE(contents.readAllStandardOutput(), QByteArray("first"));
  QTimer::singleShot(0, [&] {
    QMessageBox *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    for (QAbstractButton *button : dialog->buttons())
      if (button->text() == QStringLiteral("Overwrite"))
        button->click();
  });
  window.addPaths(QStringList() << added.fileName());
  QTRY_VERIFY_WITH_TIMEOUT(window.operation == MainWindow::None, 30000);
  contents.start(engine, QStringList() << QStringLiteral("x") << QStringLiteral("-so") << QStringLiteral("--") << archive << QStringLiteral("added.txt"));
  QVERIFY(contents.waitForFinished(30000));
  QCOMPARE(contents.exitCode(), 0);
  QCOMPARE(contents.readAllStandardOutput(), QByteArray("second"));

  window.table->setCurrentCell(1, 0);
  QTimer::singleShot(0, [&] {
    QMessageBox *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    dialog->button(QMessageBox::Yes)->click();
  });
  window.deleteSelected();
  QTRY_VERIFY_WITH_TIMEOUT(window.operation == MainWindow::None && window.table->rowCount() == 1, 30000);
  for (const ArchiveEntry &entry : window.archiveEntries)
    QVERIFY(entry.path != QStringLiteral("added.txt"));
  QVERIFY(window.folders.contains(QStringLiteral("input/nested")));
  window.tree->setCurrentItem(window.folders.value(QStringLiteral("input")));
  QTimer::singleShot(0, [&] {
    QMessageBox *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    dialog->button(QMessageBox::Yes)->click();
  });
  window.deleteSelected();
  QTRY_VERIFY_WITH_TIMEOUT(window.operation == MainWindow::None && window.archiveEntries.isEmpty(), 30000);
  QSettings().clear();
}

QTEST_MAIN(GuiTest)
#include "GuiTest.moc"