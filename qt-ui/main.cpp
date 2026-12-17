#include "ArchiveListing.h"

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QCloseEvent>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QHeaderView>
#include <QIcon>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QScopedValueRollback>
#include <QSharedPointer>
#include <QShortcut>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextCodec>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <functional>

class ArchiveTable : public QTableWidget
{
public:
  std::function<void()> startArchiveDrag;

protected:
  bool viewportEvent(QEvent *event) override
  {
    if (dragActive && (event->type() == QEvent::MouseButtonPress ||
        event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::MouseButtonDblClick ||
        event->type() == QEvent::MouseMove))
      return true;
    return QTableWidget::viewportEvent(event);
  }

  void startDrag(Qt::DropActions) override
  {
    if (dragActive || !startArchiveDrag)
      return;
    QScopedValueRollback<bool> guard(dragActive, true);
    startArchiveDrag();
  }

private:
  bool dragActive = false;
};

class MainWindow : public QMainWindow
{
public:
  MainWindow();
  void openArchivePath(const QString &path);

protected:
  void closeEvent(QCloseEvent *event) override;
  bool eventFilter(QObject *watched, QEvent *event) override;
  void dragEnterEvent(QDragEnterEvent *event) override;
  void dragMoveEvent(QDragMoveEvent *event) override;
  void dropEvent(QDropEvent *event) override;

private:
  enum Operation { None, Listing, Creating, Extracting, Previewing, Adding, Deleting };
  void openArchive();
  void createArchive(bool folder);
  void addToArchive(bool folder);
  void addPaths(const QStringList &paths);
  void addDroppedFiles(const QStringList &paths);
  bool acceptsDrop(const QMimeData *mime, QObject *source) const;
  void handleDrop(const QMimeData *mime);
  void deleteSelected();
  void extractArchive();
  void dragSelected();
  QStringList selectedArchivePaths() const;
  QStringList prepareDragFiles(const QStringList &paths);
  void previewSelected();
  virtual void showPreview();
  void chooseEngine();
  void start(Operation operation, const QStringList &arguments, const QString &workingDirectory = QString());
  void finish(int exitCode, QProcess::ExitStatus exitStatus);
  void showEntries(const QList<ArchiveEntry> &entries);
  void showFolder(QTreeWidgetItem *item);
  void setBusy(bool busy);
  void openPendingRequest();
  QString enginePath();
  QTreeWidgetItem *ensureFolder(const QString &path);

  QTreeWidget *tree;
  QTableWidget *table;
  QProgressBar *progress;
  QAction *openAction;
  QAction *createAction;
  QAction *extractAction;
  QAction *addAction;
  QAction *deleteAction;
  QAction *engineAction;
  QAction *cancelAction;
  QProcess process;
  Operation operation = None;
  QString archivePath;
  QString pendingArchive;
  QString pendingOpenRequest;
  QString pendingOutput;
  QString pendingDropFolder;
  QString previewPath;
  QSharedPointer<QTemporaryDir> previewDirectory;
  QSharedPointer<QTemporaryDir> pendingDropDirectory;
  QList<QSharedPointer<QTemporaryDir> > dragDirectories;
  QFile previewFile;
  QByteArray output;
  QByteArray errors;
  QList<ArchiveEntry> archiveEntries;
  QMap<QString, QTreeWidgetItem *> folders;
  bool cancelled = false;
  bool previewWriteFailed = false;
  bool preparingDrag = false;
  bool dragging = false;
};

#ifndef Q_OS_MAC
static const int kPreviewLimit = 10 * 1024 * 1024;
#endif

MainWindow::MainWindow()
{
  setWindowTitle(tr("p7zip"));
  resize(1000, 620);
  setAcceptDrops(true);

  QToolBar *toolbar = addToolBar(tr("Archive"));
  toolbar->setMovable(false);
  toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  openAction = toolbar->addAction(style()->standardIcon(QStyle::SP_DialogOpenButton), tr("Open"));
  createAction = toolbar->addAction(style()->standardIcon(QStyle::SP_FileDialogNewFolder), tr("Create"));
  QMenu *createMenu = new QMenu(this);
  QAction *createFilesAction = createMenu->addAction(tr("From files..."));
  QAction *createFolderAction = createMenu->addAction(tr("From folder..."));
  createAction->setMenu(createMenu);
  extractAction = toolbar->addAction(style()->standardIcon(QStyle::SP_DialogSaveButton), tr("Extract"));
  addAction = toolbar->addAction(style()->standardIcon(QStyle::SP_FileDialogNewFolder), tr("Add"));
  QMenu *addMenu = new QMenu(this);
  QAction *addFilesAction = addMenu->addAction(tr("Files..."));
  QAction *addFolderAction = addMenu->addAction(tr("Folder..."));
  addAction->setMenu(addMenu);
  deleteAction = toolbar->addAction(style()->standardIcon(QStyle::SP_TrashIcon), tr("Delete"));
  toolbar->addSeparator();
  cancelAction = toolbar->addAction(style()->standardIcon(QStyle::SP_DialogCancelButton), tr("Cancel"));
  cancelAction->setVisible(false);
  engineAction = menuBar()->addMenu(tr("Settings"))->addAction(tr("Choose 7zz executable..."));

  QWidget *content = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(content);
  QSplitter *splitter = new QSplitter;
  tree = new QTreeWidget;
  tree->setHeaderLabel(tr("Folders"));
  tree->setMinimumWidth(150);
  tree->viewport()->setAcceptDrops(true);
  tree->viewport()->installEventFilter(this);
  ArchiveTable *archiveTable = new ArchiveTable;
  table = archiveTable;
  archiveTable->setDragEnabled(true);
  archiveTable->startArchiveDrag = [this] { dragSelected(); };
  table->setColumnCount(3);
  table->setHorizontalHeaderLabels(QStringList() << tr("Name") << tr("Size") << tr("Modified"));
  table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
  table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  table->verticalHeader()->hide();
  table->setSelectionBehavior(QAbstractItemView::SelectRows);
  table->setSelectionMode(QAbstractItemView::ExtendedSelection);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->setAlternatingRowColors(true);
  table->installEventFilter(this);
  table->viewport()->setAcceptDrops(true);
  table->viewport()->installEventFilter(this);
  splitter->addWidget(tree);
  splitter->addWidget(table);
  splitter->setStretchFactor(1, 1);
  splitter->setSizes(QList<int>() << 230 << 770);
  layout->addWidget(splitter);
  setCentralWidget(content);
  progress = new QProgressBar;
  progress->setRange(0, 0);
  progress->setFixedWidth(130);
  progress->hide();
  statusBar()->addPermanentWidget(progress);
  statusBar()->showMessage(tr("Ready"));
  extractAction->setEnabled(false);
  addAction->setEnabled(false);
  deleteAction->setEnabled(false);

  connect(openAction, &QAction::triggered, this, [this] { openArchive(); });
  connect(createFilesAction, &QAction::triggered, this, [this] { createArchive(false); });
  connect(createFolderAction, &QAction::triggered, this, [this] { createArchive(true); });
  connect(extractAction, &QAction::triggered, this, [this] { extractArchive(); });
  connect(addFilesAction, &QAction::triggered, this, [this] { addToArchive(false); });
  connect(addFolderAction, &QAction::triggered, this, [this] { addToArchive(true); });
  connect(deleteAction, &QAction::triggered, this, [this] { deleteSelected(); });
  connect(engineAction, &QAction::triggered, this, [this] { chooseEngine(); });
  connect(cancelAction, &QAction::triggered, this, [this] { cancelled = true; process.kill(); });
  connect(tree, &QTreeWidget::currentItemChanged, this,
      [this](QTreeWidgetItem *item) { showFolder(item); setBusy(operation != None); });
    connect(table, &QTableWidget::itemSelectionChanged, this,
      [this] { setBusy(operation != None); });
  connect(table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
    QTableWidgetItem *item = table->item(row, 0);
    if (item && item->data(Qt::UserRole).isValid() && folders.contains(item->data(Qt::UserRole).toString()))
      tree->setCurrentItem(folders.value(item->data(Qt::UserRole).toString()));
  });
  connect(&process, &QProcess::readyReadStandardOutput, this, [this] {
    const QByteArray data = process.readAllStandardOutput();
    if (operation == Previewing)
    {
      if (previewFile.write(data) != data.size())
      {
        previewWriteFailed = true;
        process.kill();
      }
    }
    else
      output += data;
  });
  connect(&process, &QProcess::readyReadStandardError, this, [this] { errors += process.readAllStandardError(); });
  connect(&process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
      this, [this](int code, QProcess::ExitStatus status) { finish(code, status); });
  connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart)
    {
      errors += process.errorString().toUtf8();
      finish(-1, QProcess::CrashExit);
    }
  });
}

QString MainWindow::enginePath()
{
  QSettings settings;
  QString path = settings.value(QStringLiteral("engine")).toString();
  if (!path.isEmpty() && QFileInfo(path).isExecutable())
    return path;
  path = qEnvironmentVariable("P7ZIP_7ZZ");
  if (!path.isEmpty() && QFileInfo(path).isExecutable())
    return path;
  path = QCoreApplication::applicationDirPath() +
#ifdef Q_OS_WIN
      QStringLiteral("/7zz.exe");
#else
      QStringLiteral("/7zz");
#endif
  if (QFileInfo(path).isExecutable())
    return path;
  path = QStandardPaths::findExecutable(QStringLiteral("7zz"));
  return path.isEmpty() ? QStandardPaths::findExecutable(QStringLiteral("7z")) : path;
}

void MainWindow::chooseEngine()
{
  const QString path = QFileDialog::getOpenFileName(this, tr("Choose 7zz executable"));
  if (path.isEmpty())
    return;
  if (!QFileInfo(path).isExecutable())
  {
    QMessageBox::warning(this, tr("Invalid executable"), tr("Choose an executable file."));
    return;
  }
  QSettings().setValue(QStringLiteral("engine"), path);
}

void MainWindow::openArchive()
{
  const QString path = QFileDialog::getOpenFileName(this, tr("Open archive"));
  openArchivePath(path);
}

void MainWindow::openArchivePath(const QString &path)
{
  if (path.isEmpty())
    return;
  const QString absolutePath = QFileInfo(path).absoluteFilePath();
  if (operation == Listing && pendingArchive == absolutePath)
    return;
  if (operation != None || preparingDrag || dragging)
  {
    pendingOpenRequest = absolutePath;
    return;
  }
  pendingArchive = absolutePath;
  start(Listing, QStringList() << QStringLiteral("l") << QStringLiteral("-slt")
      << QStringLiteral("-sccUTF-8") << QStringLiteral("--") << pendingArchive);
}

void MainWindow::openPendingRequest()
{
  if (pendingOpenRequest.isEmpty() || operation != None || preparingDrag || dragging)
    return;
  const QString path = pendingOpenRequest;
  pendingOpenRequest.clear();
  openArchivePath(path);
}

void MainWindow::createArchive(bool folder)
{
  QStringList files;
  if (folder)
  {
    const QString directory = QFileDialog::getExistingDirectory(this, tr("Choose folder to compress"));
    if (!directory.isEmpty())
      files.append(directory);
  }
  else
    files = QFileDialog::getOpenFileNames(this, tr("Choose files to compress"));
  if (files.isEmpty())
    return;
  const QString workingDirectory = QFileInfo(files.first()).absolutePath();
  for (const QString &file : files)
    if (QFileInfo(file).absolutePath() != workingDirectory)
    {
      QMessageBox::warning(this, tr("Different folders"), tr("Choose files from the same folder, or create an archive from a folder."));
      return;
    }
  const QString sevenZipFilter = tr("7z archive (*.7z)");
  const QString zipFilter = tr("ZIP archive (*.zip)");
  QString selectedFilter = sevenZipFilter;
  QString path = QFileDialog::getSaveFileName(this, tr("Create archive"),
      workingDirectory + QStringLiteral("/archive"),
      sevenZipFilter + QStringLiteral(";;") + zipFilter, &selectedFilter);
  if (path.isEmpty())
    return;
  const QString extension = selectedFilter == zipFilter ? QStringLiteral(".zip") : QStringLiteral(".7z");
  if (QFileInfo(path).suffix().isEmpty())
    path += extension;
  if (!path.endsWith(extension, Qt::CaseInsensitive))
  {
    QMessageBox::warning(this, tr("Archive format"), tr("The filename must end in %1 for the selected format.").arg(extension));
    return;
  }
  if (folder && QDir(files.first()).relativeFilePath(path).split(QLatin1Char('/')).first() != QLatin1String(".."))
  {
    QMessageBox::warning(this, tr("Invalid archive location"), tr("Choose a location outside the folder being compressed."));
    return;
  }
  if (QFileInfo::exists(path))
  {
    QMessageBox::warning(this, tr("Archive already exists"), tr("Choose a new archive name to avoid modifying an existing file."));
    return;
  }
  pendingArchive = path;
  QStringList arguments = QStringList() << QStringLiteral("a") << QStringLiteral("-bd")
      << QStringLiteral("-sccUTF-8") << QStringLiteral("--") << path;
  for (const QString &file : files)
    arguments.append(QFileInfo(file).fileName());
  start(Creating, arguments, workingDirectory);
}

void MainWindow::extractArchive()
{
  if (archivePath.isEmpty())
    return;
  const QString directory = QFileDialog::getExistingDirectory(this, tr("Choose extraction folder"),
      QFileInfo(archivePath).absolutePath());
  if (directory.isEmpty())
    return;
  pendingOutput = directory;
  start(Extracting, QStringList() << QStringLiteral("x") << QStringLiteral("-bd")
      << QStringLiteral("-sccUTF-8") << QStringLiteral("-aos")
      << (QStringLiteral("-o") + directory) << QStringLiteral("--") << archivePath);
}

QStringList MainWindow::selectedArchivePaths() const
{
  QStringList paths;
  const QModelIndexList rows = table->selectionModel()->selectedRows();
  for (const QModelIndex &row : rows)
  {
    const QTableWidgetItem *item = table->item(row.row(), 0);
    if (!item)
      continue;
    const QVariant filePath = item->data(Qt::UserRole + 1);
    const QString path = filePath.isValid() ? filePath.toString() : item->data(Qt::UserRole).toString();
    const QStringList parts = path.split(QLatin1Char('/'));
    if (path.isEmpty() || QDir::isAbsolutePath(path) || parts.contains(QStringLiteral("..")) ||
        parts.contains(QStringLiteral(".")) || parts.contains(QString()))
      return QStringList();
    if (!paths.contains(path))
      paths.append(path);
  }
  return paths;
}

QStringList MainWindow::prepareDragFiles(const QStringList &paths)
{
  if (paths.isEmpty() || archivePath.isEmpty() || operation != None || preparingDrag)
    return QStringList();
  QScopedValueRollback<bool> preparationGuard(preparingDrag, true);
  const QString engine = enginePath();
  if (engine.isEmpty())
  {
    QMessageBox::warning(this, tr("7zz not found"), tr("Choose the 7zz executable in Settings."));
    return QStringList();
  }
  QSharedPointer<QTemporaryDir> directory(new QTemporaryDir);
  if (!directory->isValid())
  {
    QMessageBox::warning(this, tr("Extraction failed"), tr("Could not create a temporary folder."));
    return QStringList();
  }
  QProcess extraction;
  extraction.setStandardOutputFile(QProcess::nullDevice());
  QStringList arguments = QStringList() << QStringLiteral("x") << QStringLiteral("-bd")
      << QStringLiteral("-spd") << QStringLiteral("-sccUTF-8")
      << (QStringLiteral("-o") + directory->path()) << QStringLiteral("--") << archivePath;
  arguments.append(paths);
  QProgressDialog progressDialog(tr("Preparing selected items..."), tr("Cancel"), 0, 0, this);
  progressDialog.setWindowModality(Qt::WindowModal);
  connect(&progressDialog, &QProgressDialog::canceled, &extraction, &QProcess::kill);
  QEventLoop loop;
  connect(&extraction, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), &loop, &QEventLoop::quit);
  connect(&extraction, &QProcess::errorOccurred, &loop, [&loop](QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart)
      loop.quit();
  });
  setBusy(true);
  extraction.start(engine, arguments);
  extraction.closeWriteChannel();
  QTimer::singleShot(500, &progressDialog, &QProgressDialog::show);
  loop.exec();
  setBusy(false);
  if (progressDialog.wasCanceled())
    return QStringList();
  if (extraction.exitStatus() != QProcess::NormalExit || extraction.exitCode() != 0 || extraction.error() == QProcess::FailedToStart)
  {
    QMessageBox::warning(this, tr("Extraction failed"), QString::fromUtf8(extraction.readAllStandardError()).trimmed() + QLatin1Char('\n') + extraction.errorString());
    return QStringList();
  }
  QStringList files;
  const QString canonicalRoot = QFileInfo(directory->path()).canonicalFilePath() + QLatin1Char('/');
  for (const QString &path : paths)
  {
    const QString filePath = directory->filePath(path);
    const QFileInfo info(filePath);
    if (!info.exists() || info.isSymLink() || !info.canonicalFilePath().startsWith(canonicalRoot))
    {
      QMessageBox::warning(this, tr("Extraction failed"), tr("The selected item could not be safely extracted."));
      return QStringList();
    }
    if (info.isDir())
    {
      QDirIterator iterator(filePath, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
      while (iterator.hasNext())
      {
        iterator.next();
        if (iterator.fileInfo().isSymLink())
        {
          QMessageBox::warning(this, tr("Extraction failed"), tr("Folders containing symbolic links cannot be dragged out."));
          return QStringList();
        }
      }
    }
    files.append(filePath);
  }
  dragDirectories.append(directory);
  return files;
}

void MainWindow::dragSelected()
{
  if (dragging)
    return;
  QScopedValueRollback<bool> dragGuard(dragging, true);
  const QStringList files = prepareDragFiles(selectedArchivePaths());
  if (files.isEmpty())
  {
    QTimer::singleShot(0, this, [this] { openPendingRequest(); });
    return;
  }
  QList<QUrl> urls;
  for (const QString &file : files)
    urls.append(QUrl::fromLocalFile(file));
  QMimeData *mime = new QMimeData;
  mime->setUrls(urls);
  QDrag *drag = new QDrag(table);
  drag->setMimeData(mime);
  drag->exec(Qt::CopyAction);
  QTimer::singleShot(0, this, [this] { openPendingRequest(); });
}

void MainWindow::addToArchive(bool folder)
{
  if (operation != None || archivePath.isEmpty())
    return;
  if (folder)
  {
    const QString path = QFileDialog::getExistingDirectory(this, tr("Add folder to archive"));
    if (!path.isEmpty())
      addPaths(QStringList() << path);
  }
  else
    addPaths(QFileDialog::getOpenFileNames(this, tr("Add files to archive")));
}

void MainWindow::addPaths(const QStringList &paths)
{
  if (paths.isEmpty() || operation != None || archivePath.isEmpty())
    return;
  const QString workingDirectory = QFileInfo(paths.first()).absolutePath();
  QStringList arguments = QStringList() << QStringLiteral("a") << QStringLiteral("-bd")
      << QStringLiteral("-sccUTF-8") << QStringLiteral("--") << archivePath;
  for (const QString &path : paths)
  {
    const QFileInfo file(path);
    if (!file.exists() || file.absolutePath() != workingDirectory || file.absoluteFilePath() == QFileInfo(archivePath).absoluteFilePath() ||
      (file.isDir() && !QDir(file.absoluteFilePath()).relativeFilePath(archivePath).startsWith(QLatin1String("../"))))
    {
      QMessageBox::warning(this, tr("Cannot add files"), tr("Choose existing files from one folder, separate from the archive."));
      return;
    }
    const QString name = file.fileName();
    bool conflict = false;
    for (const ArchiveEntry &entry : archiveEntries)
      if (entry.path.compare(name, Qt::CaseInsensitive) == 0 ||
          entry.path.startsWith(name + QLatin1Char('/'), Qt::CaseInsensitive))
      {
        conflict = true;
        break;
      }
    if (conflict)
    {
      QMessageBox dialog(QMessageBox::Question, tr("Already in archive"),
          tr("%1 already exists in the archive. What should happen?").arg(name), QMessageBox::NoButton, this);
      QPushButton *overwrite = dialog.addButton(tr("Overwrite"), QMessageBox::AcceptRole);
      QPushButton *skip = dialog.addButton(tr("Skip"), QMessageBox::ActionRole);
      dialog.addButton(tr("Cancel"), QMessageBox::RejectRole);
      dialog.setDefaultButton(skip);
      dialog.exec();
      if (dialog.clickedButton() == skip)
        continue;
      if (dialog.clickedButton() != overwrite)
        return;
    }
    arguments.append(name);
  }
  if (arguments.size() == 5)
    return;
  start(Adding, arguments, workingDirectory);
}

bool MainWindow::acceptsDrop(const QMimeData *mime, QObject *source) const
{
  if (operation != None || preparingDrag || dragging || !mime || !mime->hasUrls())
    return false;
  if (source && (source == table || source == tree ||
      (qobject_cast<QWidget *>(source) && isAncestorOf(qobject_cast<QWidget *>(source)))))
    return false;
  const QList<QUrl> urls = mime->urls();
  if (urls.isEmpty())
    return false;
  for (const QUrl &url : urls)
    if (!url.isLocalFile())
      return false;
  if (archivePath.isEmpty())
  {
    const QStringList extensions = QStringList() << QStringLiteral("7z") << QStringLiteral("zip")
        << QStringLiteral("rar") << QStringLiteral("tar") << QStringLiteral("gz") << QStringLiteral("tgz")
        << QStringLiteral("bz2") << QStringLiteral("tbz2") << QStringLiteral("xz") << QStringLiteral("txz")
        << QStringLiteral("zst") << QStringLiteral("tzst") << QStringLiteral("jar") << QStringLiteral("iso")
        << QStringLiteral("cab") << QStringLiteral("wim") << QStringLiteral("arj") << QStringLiteral("lzma")
        << QStringLiteral("lz") << QStringLiteral("z");
    return urls.size() == 1 && QFileInfo(urls.first().toLocalFile()).isFile() &&
        extensions.contains(QFileInfo(urls.first().toLocalFile()).suffix().toLower());
  }
  return true;
}

void MainWindow::handleDrop(const QMimeData *mime)
{
  QStringList paths;
  for (const QUrl &url : mime->urls())
    paths.append(url.toLocalFile());
  if (archivePath.isEmpty())
    openArchivePath(paths.first());
  else
    addDroppedFiles(paths);
}

void MainWindow::addDroppedFiles(const QStringList &paths)
{
  if (paths.isEmpty() || archivePath.isEmpty() || operation != None || !tree->currentItem())
    return;
  const QString target = tree->currentItem()->data(0, Qt::UserRole).toString();
  const QStringList parts = target.split(QLatin1Char('/'), Qt::SkipEmptyParts);
  if (QDir::isAbsolutePath(target) || parts.contains(QStringLiteral("..")) || parts.contains(QStringLiteral(".")))
  {
    QMessageBox::warning(this, tr("Cannot add files"), tr("The selected archive folder has an unsafe path."));
    return;
  }
  QSharedPointer<QTemporaryDir> directory(new QTemporaryDir);
  if (!directory->isValid() || !QDir(directory->path()).mkpath(target.isEmpty() ? QStringLiteral(".") : target))
  {
    QMessageBox::warning(this, tr("Cannot add files"), tr("Could not create a temporary folder."));
    return;
  }
  QStringList arguments = QStringList() << QStringLiteral("a") << QStringLiteral("-bd")
      << QStringLiteral("-spd") << QStringLiteral("-sccUTF-8") << QStringLiteral("--") << archivePath;
  QStringList names;
  for (const QString &path : paths)
  {
    const QFileInfo file(path);
    if (!file.isFile() || file.canonicalFilePath() == QFileInfo(archivePath).canonicalFilePath())
    {
      QMessageBox::warning(this, tr("Cannot add files"), tr("Drop regular files other than the archive itself."));
      return;
    }
    const QString name = file.fileName();
    if (names.contains(name, Qt::CaseInsensitive))
    {
      QMessageBox::warning(this, tr("Cannot add files"), tr("Dropped files must have distinct names."));
      return;
    }
    names.append(name);
    const QString entryPath = target.isEmpty() ? name : target + QLatin1Char('/') + name;
    bool conflict = false;
    for (const ArchiveEntry &entry : archiveEntries)
      if (entry.path.compare(entryPath, Qt::CaseInsensitive) == 0 ||
          entry.path.startsWith(entryPath + QLatin1Char('/'), Qt::CaseInsensitive))
      {
        conflict = true;
        break;
      }
    if (conflict)
    {
      QMessageBox dialog(QMessageBox::Question, tr("Already in archive"),
          tr("%1 already exists in the archive. What should happen?").arg(entryPath), QMessageBox::NoButton, this);
      QPushButton *overwrite = dialog.addButton(tr("Overwrite"), QMessageBox::AcceptRole);
      QPushButton *skip = dialog.addButton(tr("Skip"), QMessageBox::ActionRole);
      dialog.addButton(tr("Cancel"), QMessageBox::RejectRole);
      dialog.setDefaultButton(skip);
      dialog.exec();
      if (dialog.clickedButton() == skip)
        continue;
      if (dialog.clickedButton() != overwrite)
        return;
    }
    const QString stagedPath = QDir(directory->path()).filePath(entryPath);
#ifdef Q_OS_WIN
    const bool staged = QFile::copy(file.absoluteFilePath(), stagedPath);
#else
    const bool staged = QFile::link(file.absoluteFilePath(), stagedPath);
#endif
    if (!staged)
    {
      QMessageBox::warning(this, tr("Cannot add files"), tr("Could not prepare %1 for adding.").arg(name));
      return;
    }
    arguments.append(entryPath);
  }
  if (arguments.size() == 6)
    return;
  pendingDropDirectory = directory;
  pendingDropFolder = target;
  start(Adding, arguments, directory->path());
  if (operation != Adding)
  {
    pendingDropDirectory.clear();
    pendingDropFolder.clear();
  }
}

void MainWindow::deleteSelected()
{
  if (operation != None || archivePath.isEmpty())
    return;
  QStringList paths;
  const QModelIndexList rows = table->selectionModel()->selectedRows();
  for (const QModelIndex &row : rows)
  {
    QTableWidgetItem *item = table->item(row.row(), 0);
    if (item)
    {
      const QVariant filePath = item->data(Qt::UserRole + 1);
      const QString path = filePath.isValid() ? filePath.toString() : item->data(Qt::UserRole).toString();
      if (!path.isEmpty() && !paths.contains(path))
        paths.append(path);
    }
  }
  if (paths.isEmpty() && tree->currentItem())
  {
    const QString folder = tree->currentItem()->data(0, Qt::UserRole).toString();
    if (!folder.isEmpty())
      paths.append(folder);
  }
  if (paths.isEmpty() || QMessageBox::question(this, tr("Delete from archive"),
      tr("Delete %1 selected item(s) from the archive? This cannot be undone.").arg(paths.size())) != QMessageBox::Yes)
    return;
  QStringList arguments = QStringList() << QStringLiteral("d") << QStringLiteral("-bd")
      << QStringLiteral("-sccUTF-8") << QStringLiteral("-spd") << QStringLiteral("--") << archivePath;
  arguments.append(paths);
  start(Deleting, arguments);
}

void MainWindow::previewSelected()
{
  if (operation != None || archivePath.isEmpty())
    return;
  const QModelIndexList rows = table->selectionModel()->selectedRows();
  if (rows.size() != 1)
    return;
  QTableWidgetItem *item = table->item(rows.first().row(), 0);
  if (!item || !item->data(Qt::UserRole + 1).isValid())
    return;
  previewPath = item->data(Qt::UserRole + 1).toString();
  previewDirectory.reset(new QTemporaryDir);
  if (!previewDirectory->isValid())
  {
    QMessageBox::warning(this, tr("Preview unavailable"), tr("Could not create a temporary folder."));
    return;
  }
  previewFile.setFileName(previewDirectory->filePath(QFileInfo(previewPath).fileName()));
  if (!previewFile.open(QIODevice::WriteOnly))
  {
    QMessageBox::warning(this, tr("Preview unavailable"), previewFile.errorString());
    previewDirectory.clear();
    return;
  }
  start(Previewing, QStringList() << QStringLiteral("x") << QStringLiteral("-bd")
      << QStringLiteral("-so") << QStringLiteral("-spd") << QStringLiteral("-sccUTF-8")
      << QStringLiteral("--") << archivePath << previewPath);
  if (operation != Previewing)
  {
    previewFile.close();
    previewDirectory.clear();
  }
}

void MainWindow::showPreview()
{
#ifdef Q_OS_MAC
  QProcess *viewer = new QProcess(this);
  const QSharedPointer<QTemporaryDir> directory = previewDirectory;
  connect(viewer, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
      [viewer, directory](int, QProcess::ExitStatus) { viewer->deleteLater(); });
  connect(viewer, &QProcess::errorOccurred, this, [this, viewer, directory](QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart)
    {
      QMessageBox::warning(this, tr("Preview unavailable"), viewer->errorString());
      viewer->deleteLater();
    }
  });
  viewer->setStandardOutputFile(QProcess::nullDevice());
  viewer->setStandardErrorFile(QProcess::nullDevice());
  viewer->start(QStringLiteral("/usr/bin/qlmanage"), QStringList() << QStringLiteral("-p") << previewFile.fileName());
#else
  if (!previewFile.open(QIODevice::ReadOnly))
  {
    QMessageBox::warning(this, tr("Preview unavailable"), previewFile.errorString());
    return;
  }
  if (previewFile.size() > kPreviewLimit)
  {
    previewFile.close();
    QMessageBox::information(this, tr("Preview unavailable"), tr("Files larger than 10 MiB cannot be previewed."));
    return;
  }
  output = previewFile.readAll();
  previewFile.close();
  QDialog *dialog = new QDialog(this);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(QFileInfo(previewPath).fileName());
  dialog->resize(760, 560);
  QVBoxLayout *layout = new QVBoxLayout(dialog);
  QBuffer buffer(&output);
  buffer.open(QIODevice::ReadOnly);
  QImageReader reader(&buffer);
  if (reader.canRead())
  {
    const QSize size = reader.size();
    if (size.isValid() && static_cast<qint64>(size.width()) * size.height() > 40000000)
    {
      layout->addWidget(new QLabel(tr("Image is too large to preview."), dialog));
    }
    else
    {
      const QImage image = reader.read();
      QLabel *imageLabel = new QLabel(dialog);
      imageLabel->setAlignment(Qt::AlignCenter);
      if (image.isNull())
        imageLabel->setText(tr("Unable to preview this image."));
      else
        imageLabel->setPixmap(QPixmap::fromImage(image).scaled(720, 520, Qt::KeepAspectRatio, Qt::SmoothTransformation));
      layout->addWidget(imageLabel);
    }
  }
  else
  {
    QTextCodec::ConverterState state;
    const QString text = QTextCodec::codecForName("UTF-8")->toUnicode(output.constData(), output.size(), &state);
    if (output.contains('\0') || state.invalidChars != 0)
      layout->addWidget(new QLabel(tr("Preview is not available for this file type."), dialog));
    else
    {
      QTextEdit *textView = new QTextEdit(dialog);
      textView->setReadOnly(true);
      textView->setPlainText(text);
      layout->addWidget(textView);
    }
  }
  QShortcut *closeShortcut = new QShortcut(QKeySequence(Qt::Key_Space), dialog);
  connect(closeShortcut, &QShortcut::activated, dialog, &QDialog::reject);
  dialog->open();
#endif
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
  if (watched == table->viewport() || watched == tree->viewport())
  {
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove)
    {
      QDragMoveEvent *drag = static_cast<QDragMoveEvent *>(event);
      if ((drag->possibleActions() & Qt::CopyAction) && acceptsDrop(drag->mimeData(), drag->source()))
      {
        drag->setDropAction(Qt::CopyAction);
        drag->accept();
      }
      else
        drag->ignore();
      return true;
    }
    if (event->type() == QEvent::Drop)
    {
      QDropEvent *drop = static_cast<QDropEvent *>(event);
      if ((drop->possibleActions() & Qt::CopyAction) && acceptsDrop(drop->mimeData(), drop->source()))
      {
        drop->setDropAction(Qt::CopyAction);
        drop->accept();
        handleDrop(drop->mimeData());
      }
      else
        drop->ignore();
      return true;
    }
  }
  if (watched == table && event->type() == QEvent::KeyPress)
  {
    QKeyEvent *key = static_cast<QKeyEvent *>(event);
    if (key->key() == Qt::Key_Space && key->modifiers() == Qt::NoModifier)
    {
      previewSelected();
      return true;
    }
  }
  return QMainWindow::eventFilter(watched, event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
  if ((event->possibleActions() & Qt::CopyAction) && acceptsDrop(event->mimeData(), event->source()))
  {
    event->setDropAction(Qt::CopyAction);
    event->accept();
  }
}

void MainWindow::dragMoveEvent(QDragMoveEvent *event)
{
  if ((event->possibleActions() & Qt::CopyAction) && acceptsDrop(event->mimeData(), event->source()))
  {
    event->setDropAction(Qt::CopyAction);
    event->accept();
  }
}

void MainWindow::dropEvent(QDropEvent *event)
{
  if ((event->possibleActions() & Qt::CopyAction) && acceptsDrop(event->mimeData(), event->source()))
  {
    event->setDropAction(Qt::CopyAction);
    event->accept();
    handleDrop(event->mimeData());
  }
}

void MainWindow::start(Operation nextOperation, const QStringList &arguments, const QString &workingDirectory)
{
  QString engine = enginePath();
  if (engine.isEmpty())
  {
    QMessageBox::information(this, tr("7zz not found"), tr("Choose the 7zz executable to continue."));
    chooseEngine();
    engine = enginePath();
    if (engine.isEmpty())
      return;
  }
  operation = nextOperation;
  output.clear();
  errors.clear();
  cancelled = false;
  previewWriteFailed = false;
  setBusy(true);
  statusBar()->showMessage(nextOperation == Listing ? tr("Opening archive...") :
      nextOperation == Creating ? tr("Creating archive...") :
      nextOperation == Previewing ? tr("Loading preview...") :
      nextOperation == Adding ? tr("Adding files...") :
      nextOperation == Deleting ? tr("Deleting items...") : tr("Extracting archive..."));
  process.setWorkingDirectory(workingDirectory);
  process.start(engine, arguments);
  process.closeWriteChannel();
}

void MainWindow::finish(int exitCode, QProcess::ExitStatus exitStatus)
{
  const QByteArray remaining = process.readAllStandardOutput();
  if (operation == Previewing)
  {
    if (previewFile.write(remaining) != remaining.size())
      previewWriteFailed = true;
    previewFile.close();
  }
  else
    output += remaining;
  errors += process.readAllStandardError();
  const Operation completed = operation;
  operation = None;
  if (completed == Adding)
    pendingDropDirectory.clear();
  setBusy(false);
  QTimer::singleShot(0, this, [this] { openPendingRequest(); });
  if (completed == Previewing && previewWriteFailed)
  {
    QMessageBox::warning(this, tr("Preview unavailable"), tr("Could not write the temporary preview file."));
    previewDirectory.clear();
    statusBar()->showMessage(tr("Preview failed"));
    return;
  }
  if (cancelled)
  {
    if (completed == Previewing)
      previewDirectory.clear();
    if (completed == Adding)
      pendingDropFolder.clear();
    statusBar()->showMessage(tr("Cancelled. Partial output may remain."));
    return;
  }
  if (exitStatus != QProcess::NormalExit || exitCode != 0)
  {
    if (completed == Previewing)
      previewDirectory.clear();
    if (completed == Adding || completed == Listing)
      pendingDropFolder.clear();
    const QString detail = QString::fromUtf8(errors + '\n' + output).trimmed();
    QMessageBox::warning(this, tr("Operation failed"), detail.isEmpty() ? tr("7zz exited with code %1.").arg(exitCode) : detail.right(6000));
    statusBar()->showMessage(tr("Operation failed"));
    return;
  }
  if (completed == Listing)
  {
    archivePath = pendingArchive;
    showEntries(parseArchiveListing(QString::fromUtf8(output)));
    if (!pendingDropFolder.isEmpty() && folders.contains(pendingDropFolder))
      tree->setCurrentItem(folders.value(pendingDropFolder));
    pendingDropFolder.clear();
    setWindowTitle(QDir::toNativeSeparators(archivePath) + QStringLiteral(" - p7zip"));
    extractAction->setEnabled(true);
    statusBar()->showMessage(tr("%1 items").arg(archiveEntries.size()));
  }
  else if (completed == Creating || completed == Adding || completed == Deleting)
  {
    if (completed != Creating)
      pendingArchive = archivePath;
    start(Listing, QStringList() << QStringLiteral("l") << QStringLiteral("-slt")
        << QStringLiteral("-sccUTF-8") << QStringLiteral("--") << pendingArchive);
  }
  else if (completed == Extracting)
    statusBar()->showMessage(tr("Extracted to %1. Existing files were skipped.").arg(pendingOutput));
  else if (completed == Previewing)
  {
    statusBar()->showMessage(tr("Ready"));
    showPreview();
    previewDirectory.clear();
  }
}

void MainWindow::setBusy(bool busy)
{
  openAction->setEnabled(!busy);
  createAction->setEnabled(!busy);
  extractAction->setEnabled(!busy && !archivePath.isEmpty());
  addAction->setEnabled(!busy && !archivePath.isEmpty());
  deleteAction->setEnabled(!busy && !archivePath.isEmpty() &&
      (!table->selectionModel()->selectedRows().isEmpty() ||
       (tree->currentItem() && !tree->currentItem()->data(0, Qt::UserRole).toString().isEmpty())));
  engineAction->setEnabled(!busy);
  cancelAction->setVisible(busy);
  progress->setVisible(busy);
}

QTreeWidgetItem *MainWindow::ensureFolder(const QString &path)
{
  if (folders.contains(path))
    return folders.value(path);
  const int separator = path.lastIndexOf(QLatin1Char('/'));
  const QString parent = separator < 0 ? QString() : path.left(separator);
  const QString name = separator < 0 ? path : path.mid(separator + 1);
  QTreeWidgetItem *item = new QTreeWidgetItem(ensureFolder(parent), QStringList(name));
  item->setData(0, Qt::UserRole, path);
  item->setIcon(0, style()->standardIcon(QStyle::SP_DirIcon));
  folders.insert(path, item);
  return item;
}

void MainWindow::showEntries(const QList<ArchiveEntry> &entries)
{
  tree->clear();
  table->setRowCount(0);
  folders.clear();
  archiveEntries = entries;
  QTreeWidgetItem *root = new QTreeWidgetItem(tree, QStringList(QFileInfo(archivePath).fileName()));
  root->setData(0, Qt::UserRole, QString());
  root->setIcon(0, style()->standardIcon(QStyle::SP_DirIcon));
  folders.insert(QString(), root);
  for (const ArchiveEntry &entry : archiveEntries)
  {
    QString path = entry.path;
    while (path.endsWith(QLatin1Char('/')))
      path.chop(1);
    const int separator = path.lastIndexOf(QLatin1Char('/'));
    const QString parent = separator < 0 ? QString() : path.left(separator);
    ensureFolder(entry.directory ? path : parent);
  }
  root->setExpanded(true);
  tree->setCurrentItem(root);
  showFolder(root);
}

void MainWindow::showFolder(QTreeWidgetItem *item)
{
  table->setRowCount(0);
  if (!item)
    return;
  const QString folder = item->data(0, Qt::UserRole).toString();
  for (int index = 0; index < item->childCount(); ++index)
  {
    QTreeWidgetItem *child = item->child(index);
    const int row = table->rowCount();
    table->insertRow(row);
    QTableWidgetItem *name = new QTableWidgetItem(child->icon(0), child->text(0));
    name->setData(Qt::UserRole, child->data(0, Qt::UserRole));
    table->setItem(row, 0, name);
    table->setItem(row, 1, new QTableWidgetItem(QStringLiteral("--")));
    table->setItem(row, 2, new QTableWidgetItem);
  }
  for (const ArchiveEntry &entry : archiveEntries)
  {
    if (entry.directory)
      continue;
    const int separator = entry.path.lastIndexOf(QLatin1Char('/'));
    const QString parent = separator < 0 ? QString() : entry.path.left(separator);
    if (parent != folder)
      continue;
    const int row = table->rowCount();
    table->insertRow(row);
    QTableWidgetItem *name = new QTableWidgetItem(style()->standardIcon(QStyle::SP_FileIcon), entry.path.mid(separator + 1));
    name->setData(Qt::UserRole + 1, entry.path);
    table->setItem(row, 0, name);
    QTableWidgetItem *size = new QTableWidgetItem(entry.size.isEmpty() ? QStringLiteral("--") : entry.size);
    size->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    table->setItem(row, 1, size);
    table->setItem(row, 2, new QTableWidgetItem(entry.modified));
  }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
  if (process.state() != QProcess::NotRunning &&
      QMessageBox::question(this, tr("Operation in progress"), tr("Cancel the current operation and quit?")) != QMessageBox::Yes)
  {
    event->ignore();
    return;
  }
  if (process.state() != QProcess::NotRunning)
  {
    cancelled = true;
    process.kill();
    process.waitForFinished(3000);
  }
  event->accept();
}

class FileOpenRouter : public QObject
{
public:
  explicit FileOpenRouter(MainWindow *window) : QObject(window), window(window) {}

protected:
  bool eventFilter(QObject *watched, QEvent *event) override
  {
    if (event->type() == QEvent::FileOpen)
    {
      const QString path = static_cast<QFileOpenEvent *>(event)->file();
      if (!path.isEmpty())
      {
        window->openArchivePath(path);
        return true;
      }
    }
    return QObject::eventFilter(watched, event);
  }

private:
  MainWindow *window;
};

QString archiveFromArguments(const QStringList &arguments)
{
  for (int index = 1; index < arguments.size(); ++index)
    if (!arguments.at(index).startsWith(QLatin1String("-psn_")))
      return arguments.at(index);
  return QString();
}

int main(int argc, char **argv)
{
  QApplication application(argc, argv);
  QCoreApplication::setOrganizationName(QStringLiteral("p7zip"));
  QCoreApplication::setApplicationName(QStringLiteral("p7zip-gui"));
  application.setWindowIcon(QIcon(QStringLiteral(":/icons/7zip.png")));
  MainWindow window;
  FileOpenRouter router(&window);
  application.installEventFilter(&router);
  window.show();
  const QString path = archiveFromArguments(application.arguments());
  if (!path.isEmpty())
    QTimer::singleShot(0, &window, [&window, path] { window.openArchivePath(path); });
  return application.exec();
}