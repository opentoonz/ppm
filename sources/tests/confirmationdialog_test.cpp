#include "actionconfirmationdialog.h"

#include <QComboBox>
#include <QFile>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <filesystem>
#include <memory>

class ConfirmationDialogTest : public QObject {
  Q_OBJECT

  static bool write(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
  }

  static QByteArray read(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
  }

private slots:
  void initTestCase() {
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setApplicationName("PPM-confirmation-tests");
  }

  void missingSourceStopsAction() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString cue    = temp.filePath("cue.clip");
    const QString dest   = temp.filePath("existing.clip");
    const QString marker = temp.filePath("next.txt");
    QVERIFY(write(cue, "drawing"));
    QVERIFY(write(dest, "keep"));
    Workflow wf{0, 0, "Layout", Qt::white};
    wf.protocols = {{Digital,
                     cue,
                     {{"Approve",
                       {{Step_Rename, {dest}}, {Step_CreateCueFile, {marker}}},
                       {}}}}};
    auto* wm     = WorkflowManager::instance();
    wm->setWorkflows({wf});
    wm->setProjectRootPath(temp.path());
    wm->setInfoFolderPath(temp.filePath("info"));
    wm->setLogRootPath(temp.filePath("logs"));
    wm->setFlowGroupInfos({{0, FlowGroupInfo{}}});
    ActionConfirmationDialog dialog({0, 0, {cue}, "00", "0001"}, 0, false);
    QVERIFY(QFile::remove(cue));
    QString details;
    QTimer::singleShot(0, &dialog, [&] {
      auto* warning =
          qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (!warning) return;
      details = warning->detailedText();
      warning->accept();
    });
    QMetaObject::invokeMethod(&dialog, "onOkClicked");
    QCOMPARE(dialog.failedActionIndexes(), QList<int>{0});
    QVERIFY(details.contains("missing") && details.contains(cue));
    QCOMPARE(read(dest), "keep");
    QVERIFY(!QFileInfo::exists(marker));
  }

  void sourceRemovedDuringOverwriteQuestion() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString source = temp.filePath("source");
    const QString a = temp.filePath("a"), b = temp.filePath("b");
    QVERIFY(write(source, "new") && write(a, "first") && write(b, "last"));
    StepExecutor_RenameFile copy({Step_CopyFile, {source, a, b}}, {}, {},
                                 false);
    QString log;
    QVariant record;
    QTimer timer;
    int questions = 0;
    connect(&timer, &QTimer::timeout, this, [&] {
      auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (!box) return;
      if (++questions == 2) QFile::remove(source);
      box->button(QMessageBox::Yes)->click();
    });
    timer.start(1);
    QVERIFY(!copy.execute(log, record));
    QCOMPARE(questions, 2);
    QVERIFY(log.contains("missing"));
    QCOMPARE(read(a), "first");
    QCOMPARE(read(b), "last");
  }

  void renameChecksEverySource() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString first  = temp.filePath("0001.clip");
    const QString second = temp.filePath("0002.clip");
    QVERIFY(write(first, "first"));
    const ActionStep step{Step_Rename, {temp.filePath("out-[CUTNUMBER].clip")}};
    StepExecutor_Rename rename(step, {first, second}, {}, "0001_0002", false);
    QVariant record;
    QString log;
    QVERIFY(!rename.execute(log, record));
    QCOMPARE(read(first), "first");
    QVERIFY(!QFileInfo::exists(temp.filePath("out-0001.clip")));
    QVERIFY(write(second, "second"));
    QVERIFY2(rename.execute(log, record), qPrintable(log));
    QVERIFY(!QFileInfo::exists(first) && !QFileInfo::exists(second));
    StepExecutor_Rename undo(step, {first, second}, {}, "0001_0002", true);
    undo.setCheckSum(record);
    QVERIFY2(undo.execute(log, record), qPrintable(log));
    QCOMPARE(read(first), "first");
    QCOMPARE(read(second), "second");
  }

  void aliasStopsWholeCopy_data() {
    QTest::addColumn<QString>("alias");
    QTest::newRow("same path") << QString("same");
    QTest::newRow("hard link") << QString("link");
    QTest::newRow("case variant") << QString("case");
#ifdef Q_OS_WIN
    QTest::newRow("junction") << QString("junction");
    QTest::newRow("drive and UNC") << QString("unc");
#endif
  }

  void aliasStopsWholeCopy() {
    QFETCH(QString, alias);
    const QString volume =
        qEnvironmentVariable("PPM_TEST_VOLUME", QDir::tempPath());
    QTemporaryDir temp(volume + "/ppm-alias-XXXXXX");
    QVERIFY(temp.isValid());
    const QString dir = temp.filePath("src");
    QVERIFY(QDir().mkpath(dir));
    const QString source = dir + "/drawing.clip";
    const QString first  = temp.filePath("first.clip");
    QVERIFY(write(source, "original") && write(first, "keep"));
    QString target = source;
    if (alias == "link") {
      target = temp.filePath("link.clip");
      std::error_code error;
      std::filesystem::create_hard_link(QFileInfo(source).filesystemFilePath(),
                                        QFileInfo(target).filesystemFilePath(),
                                        error);
      if (error) QSKIP("Volume does not support hard links");
    } else if (alias == "case") {
      target = dir + "/DRAWING.CLIP";
      if (!QFileInfo::exists(target)) QSKIP("Case-sensitive volume");
    }
#ifdef Q_OS_WIN
    else if (alias == "junction") {
      const QString junction = temp.filePath("junction");
      QCOMPARE(QProcess::execute("cmd.exe", {"/d", "/c", "mklink", "/J",
                                             QDir::toNativeSeparators(junction),
                                             QDir::toNativeSeparators(dir)}),
               0);
      target = junction + "/drawing.clip";
    } else if (alias == "unc") {
      // PPM_TEST_UNC may name the share mounted as PPM_TEST_VOLUME.
      const QString unc = qEnvironmentVariable("PPM_TEST_UNC");
      target            = unc.isEmpty()
                              ? "//localhost/" + source.left(1) + "$" + source.mid(2)
                              : QDir(unc).filePath(QDir(volume).relativeFilePath(source));
      if (unc.isEmpty() && !QFileInfo::exists(target))
        QSKIP("No accessible UNC alias");
    }
#endif
    QCOMPARE(read(target), "original");
    StepExecutor_Copy copy({Step_Copy, {first, target}}, source, {}, "0001",
                           false);
    QVariant record;
    QString log;
    QVERIFY(!copy.execute(log, record));
    QVERIFY2(log.contains("same file"), qPrintable(log));
    QCOMPARE(read(first), "keep");
    QCOMPARE(read(source), "original");
  }

  void recursiveCopyProtectsOtherSources() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString src = temp.filePath("src"), dst = temp.filePath("dst");
    QVERIFY(QDir().mkpath(src + "/sub") && QDir().mkpath(dst + "/sub"));
    QVERIFY(write(src + "/a", "first") && write(src + "/sub/b", "second"));
    QVERIFY(write(dst + "/a", "keep"));
    // The destination for b is a different name for a, not for b.
    std::error_code error;
    std::filesystem::create_hard_link(
        QFileInfo(src + "/a").filesystemFilePath(),
        QFileInfo(dst + "/sub/b").filesystemFilePath(), error);
    if (error) QSKIP("Volume does not support hard links");
    StepExecutor_RenameFile copy(
        {Step_CopyFile, {src, temp.filePath("new"), dst}}, {}, {}, false);
    QString log;
    QVariant record;
    QVERIFY(!copy.execute(log, record));
    QVERIFY2(log.contains("same file"), qPrintable(log));
    QVERIFY(!QFileInfo::exists(temp.filePath("new")));
    QCOMPARE(read(dst + "/a"), "keep");
    QCOMPARE(read(src + "/a"), "first");
    QCOMPARE(read(dst + "/sub/b"), "first");
  }

  void renameFileOverwriteAndMissingUndoSource() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString src = temp.filePath("src"), dst = temp.filePath("dst");
    QVERIFY(write(src, "new") && write(dst, "old"));
    const ActionStep step{Step_RenameFile, {src, dst}};
    StepExecutor_RenameFile rename(step, {}, {}, false);
    QString log;
    QVariant record;
    QTimer::singleShot(0, this, [] {
      auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (box) box->button(QMessageBox::Yes)->click();
    });
    QVERIFY2(rename.execute(log, record), qPrintable(log));
    QCOMPARE(read(dst), "new");
    QVERIFY(!QFileInfo::exists(src));
    StepExecutor_RenameFile undo(step, {}, {}, true);
    undo.setCheckSum(record);
    QVERIFY(write(src, "another drawing") && QFile::remove(dst));
    QVERIFY(!undo.execute(log, record));
    QVERIFY(log.contains("missing"));
    QCOMPARE(read(src), "another drawing");
  }

  void folderConflictAndSkip() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString src = temp.filePath("src"), dst = temp.filePath("dst");
    QVERIFY(QDir().mkpath(src) && QDir().mkpath(dst));
    const QString cue = src + "/drawing.clip";
    QVERIFY(write(cue, "drawing") && write(src + "/other", "other"));
    QVERIFY(write(dst + "/drawing.clip", "keep"));
    QString log;
    QVariant record;
    StepExecutor_CopyFolderContents overwrite(
        0,
        {Step_CopyFolderContents,
         {"[ALL_WITHOUT_UI][OVERWRITE]", src, dst, src}},
        cue, {}, "0001", false);
    QVERIFY(!overwrite.execute(log, record));
    QCOMPARE(read(dst + "/drawing.clip"), "keep");
    QVERIFY(!QFileInfo::exists(dst + "/other"));
    StepExecutor_CopyFolderContents skip(
        0, {Step_CopyFolderContents, {"[ALL_WITHOUT_UI][MOVE]", src, dst, src}},
        cue, {}, "0001", false);
    QTimer::singleShot(0, this, [] {
      auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (!box) return;
      for (auto* button : box->buttons())
        if (box->buttonRole(button) == QMessageBox::NoRole) {
          button->click();
          return;
        }
      box->reject();
    });
    QVERIFY2(skip.execute(log, record), qPrintable(log));
    QCOMPARE(read(cue), "drawing");
    QCOMPARE(read(src + "/other"), "other");
    QCOMPARE(read(dst + "/drawing.clip"), "keep");
    QCOMPARE(read(dst + "/other"), "other");
  }

  void selectedFileDisappears() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString src = temp.filePath("src"), dst = temp.filePath("dst");
    QVERIFY(QDir().mkpath(src) && QDir().mkpath(dst));
    QVERIFY(write(src + "/a", "new") && write(src + "/b", "second"));
    QVERIFY(write(dst + "/a", "keep"));
    StepExecutor_CopyFolderContents copy(
        0, {Step_CopyFolderContents, {"[ALL][OVERWRITE]", src, dst}},
        src + "/a", {}, "0001", false);
    std::unique_ptr<QWidget> selection(copy.createWidget());
    QVERIFY(QFile::remove(src + "/b"));
    QString log;
    QVariant record;
    QVERIFY(!copy.execute(log, record));
    QVERIFY(log.contains("missing"));
    QCOMPARE(read(dst + "/a"), "keep");
  }

  void approveAndRewind_data() {
    QTest::addColumn<QString>("destination");
    QTest::addColumn<WorkflowType>("destinationType");
    QTest::addColumn<QString>("expectedMarker");
    QTest::newRow("director-to-layout") << QString("Layout") << WorkflowType(0)
                                        << QString("0001_r_layout.clip.txt");
    QTest::newRow("director-to-director")
        << QString("Director") << WorkflowType(1)
        << QString("0001_r_director.clip.txt");
  }

  void approveAndRewind() {
    QFETCH(QString, destination);
    QFETCH(WorkflowType, destinationType);
    QFETCH(QString, expectedMarker);
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString scene = temp.filePath("scene");
    QVERIFY(QDir().mkpath(scene));
    const QString layout   = scene + "/0001_layout.clip";
    const QString director = scene + "/0001_director.clip";
    QFile drawing(layout);
    QVERIFY(drawing.open(QIODevice::WriteOnly));
    QCOMPARE(drawing.write("drawing"), qint64(7));
    drawing.close();

    // The matching protocol is not the first one in either workflow.
    Workflow first{0, 0, "Layout", Qt::white};
    Workflow next{1, 0, "Director", Qt::white};
    first.protocols = {{Paper, {}, {}},
                       {Digital,
                        scene + "/0001[R]_layout.clip",
                        {{"Approve", {{Step_Rename, {director}}}, {1}}}}};
    next.protocols  = {{Paper, {}, {}},
                       {Digital, scene + "/0001[R]_director.clip", {}}};
    auto* manager   = WorkflowManager::instance();
    manager->setWorkflows({first, next});
    manager->setProjectRootPath(temp.path());
    manager->setInfoFolderPath(temp.filePath("info"));
    manager->setLogRootPath(temp.filePath("logs"));
    FlowGroupInfo group;
    group.idName            = "LO";
    group.takeNotationStyle = FlowGroupInfo::TakeNotation_Rewind;
    manager->setFlowGroupInfos({{0, group}});

    for (bool cancel : {true, false}) {
      ActionConfirmationDialog dialog({0, 1, {layout}, "00", "0001"}, 0, false);
      press(dialog, cancel ? "Cancel" : "OK");
      QCOMPARE(dialog.isCanceled(), cancel);
      QCOMPARE(QFileInfo::exists(layout), cancel);
      QCOMPARE(QFileInfo::exists(director), !cancel);
    }

    RewindDestinationDialog picker(1, 1);
    auto* choices = picker.findChild<QComboBox*>();
    QVERIFY(choices);
    QCOMPARE(choices->count(), 2);
    int index = choices->findText(destination);
    QVERIFY(index >= 0);
    choices->setCurrentIndex(index);
    press(picker, "Select");
    QCOMPARE(picker.destinationWorkflow(), qMakePair(destinationType, 1));

    for (bool cancel : {true, false}) {
      RewindConfirmationDialog dialog({1, 1, {director}, "00", "0001"},
                                      picker.destinationWorkflow(), false);
      press(dialog, cancel ? "Cancel" : "OK");
      QCOMPARE(dialog.isCanceled(), cancel);
      QCOMPARE(QFileInfo::exists(director), cancel);
      QCOMPARE(QFileInfo::exists(scene + "/" + expectedMarker), !cancel);
    }
    QFile archived(scene + "/old/0001_director.clip");
    QVERIFY(archived.open(QIODevice::ReadOnly));
    QCOMPARE(archived.readAll(), QByteArray("drawing"));
    QCOMPARE(manager->currentRewindSuffix("0001"), QString("_r"));
  }

#ifdef Q_OS_MACOS
  void zipCueFolderAndUndo() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString folder = temp.filePath("drawings");
    QVERIFY(QDir().mkdir(folder));
    QFile cue(folder + "/0001.clip");
    QVERIFY(cue.open(QIODevice::WriteOnly));
    QCOMPARE(cue.write("drawing"), qint64(7));
    cue.close();
    const QString zip = folder + "/0001.zip";
    const ActionStep step{Step_ZipFolder, {QString(), zip}};
    QString log;
    QVariant checkSum;
    StepExecutor_ZipFolder forward(step, cue.fileName(), "00", "0001", false);
    QVERIFY2(forward.execute(log, checkSum), qPrintable(log));
    QCOMPARE(checkSum.toString(), zip);
    QVERIFY(QFileInfo::exists(zip));
    StepExecutor_ZipFolder undo(step, cue.fileName(), "00", "0001", true);
    undo.setCheckSum(checkSum);
    QVERIFY2(undo.execute(log, checkSum), qPrintable(log));
    QVERIFY(!QFileInfo::exists(zip));
    QVERIFY(cue.open(QIODevice::ReadOnly));
    QCOMPARE(cue.readAll(), QByteArray("drawing"));
  }
#endif

private:
  static void press(QDialog& dialog, const QString& label) {
    for (auto* button : dialog.findChildren<QPushButton*>()) {
      if (button->text() == label) {
        button->click();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        return;
      }
    }
    QFAIL("Missing confirmation button");
  }
};

QTEST_MAIN(ConfirmationDialogTest)
#include "confirmationdialog_test.moc"
