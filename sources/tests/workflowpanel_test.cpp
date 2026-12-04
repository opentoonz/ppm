#include "configurationpaths.h"
#include "mainflowchartscene.h"
#include "mywindow.h"
#include "projectsettings_common.h"
#include "usersettings.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

class WorkflowPanelTest : public QObject {
  Q_OBJECT
  QTemporaryDir stuff;
  QString config;
  QString userFile;

private slots:
  void initTestCase() {
    QVERIFY(stuff.isValid());
    QStandardPaths::setTestModeEnabled(true);
    qApp->setApplicationName(QFileInfo(stuff.path()).fileName());
    const QString dir = ConfigurationPaths::configurationDirectory(
        QCoreApplication::applicationDirPath());
    QVERIFY(QDir().mkpath(dir));
    const QString path = dir + "/conf.ini";
    QVERIFY(!QFileInfo::exists(path));
    QVERIFY(!QFileInfo::exists(ConfigurationPaths::userSettingsFilePath()));
    config   = path;
    userFile = ConfigurationPaths::userSettingsFilePath();
    QSettings(config, QSettings::IniFormat)
        .setValue("StuffFolderPath", stuff.path());
    QVERIFY(QDir().mkpath(stuff.filePath("projects")));
    auto* wm = WorkflowManager::instance();
    wm->setProjectRootPath(stuff.path());
    wm->setInfoFolderPath(stuff.filePath("info"));
    wm->setLogRootPath(stuff.filePath("logs"));
    FlowGroupInfo group;
    group.idName = "Layout";
    wm->setFlowGroupInfos({{2, group}});
    Workflow first{10, 2, "Layout", Qt::white};
    Workflow second{20, 2, "Check", Qt::white};
    wm->setWorkflows({first, second});
    wm->setRoles({{0, "Artist", {}, Qt::white}});
    QVERIFY(wm->saveProject("A"));
    QVERIFY(wm->saveProject("B"));
  }

  void cleanupTestCase() {
    if (!config.isEmpty()) QFile::remove(config);
    if (!userFile.isEmpty()) QFile::remove(userFile);
  }

  void retainPanel_data() {
    QTest::addColumn<bool>("chart");
    QTest::newRow("list") << false;
    QTest::newRow("flowchart") << true;
  }

  // Use the same workflow IDs in both projects to catch state leaking between
  // them. Drive the real buttons and the reload that follows a settings save.
  void retainPanel() {
    QFETCH(bool, chart);
    auto* settings = UserSettings::instance();
    WorkflowManager::instance()->switchCurrentProject("A");
    settings->saveLeftPanelFlowchartMode(false);
    for (const QString& name : {QString("A"), QString("B")})
      settings->saveListIndices(name, {}, {}, {});

    MyWindow window;
    window.m_expandButtonGroup->button(2)->click();
    QList<int> checked, expanded, unlocked;
    settings->loadListIndices("A", checked, expanded, unlocked);
    QCOMPARE(expanded, QList<int>{2});
    if (chart) window.m_viewModeToggleButton->click();
    window.m_buttonGroup->button(10)->click();
    window.m_lockButtonGroup->button(10)->click();

    auto* wm = WorkflowManager::instance();
    refreshTmpSettingsFromProject();
    tmpSettings.projectTitle = "Updated title";
    QVERIFY(saveTmpSettingsToProject(nullptr, "A"));
    window.applySavedProjectSettings("A");
    QCOMPARE(wm->projectTitle(), "Updated title");
    QVERIFY(window.m_buttonGroup->button(10)->isChecked());
    QVERIFY(!window.m_lockButtonGroup->button(10)->isChecked());
    if (!chart) QVERIFY(window.m_expandButtonGroup->button(2)->isChecked());

    window.m_prjCombo->setCurrentText("B");
    QVERIFY(!window.m_buttonGroup->button(10)->isChecked());
    QVERIFY(window.m_lockButtonGroup->button(10)->isChecked());
    window.m_prjCombo->setCurrentText("A");
    QVERIFY(window.m_buttonGroup->button(10)->isChecked());
    QVERIFY(!window.m_lockButtonGroup->button(10)->isChecked());

    // A group click updates its members programmatically. Save the copy while
    // the same view is active, including list expansion hidden in chart mode.
    if (chart)
      window.m_flowchartWfTypeToGroupCheckbox.value(20)->click();
    else
      window.m_checkAtOnceButtonGroup->button(2)->click();
    QVERIFY(window.m_buttonGroup->button(20)->isChecked());
    window.m_prjCombo->setCurrentText("B");
    window.m_prjCombo->setCurrentText("A");
    QVERIFY(window.m_buttonGroup->button(20)->isChecked());
    if (chart) {
      // Both workflows have the same role. Its single palette button clears
      // both, even though the workflow checkboxes receive no click signal.
      auto* palette = window.m_mainRolePalette;
      QTest::mouseClick(palette, Qt::LeftButton, Qt::NoModifier,
                        palette->rect().center());
      window.m_prjCombo->setCurrentText("B");
      window.m_prjCombo->setCurrentText("A");
      QVERIFY(!window.m_buttonGroup->button(10)->isChecked());
      QVERIFY(!window.m_buttonGroup->button(20)->isChecked());
      QTest::mouseClick(palette, Qt::LeftButton, Qt::NoModifier,
                        palette->rect().center());
    }
    const QString copy = chart ? "chartCopy" : "listCopy";
    refreshTmpSettingsFromProject();
    QVERIFY(saveTmpSettingsToProject(nullptr, copy));
    // The save button leaves the settings dialog open. The copy must already
    // have the state, even if a later save selects a different project ID.
    checked.clear();
    expanded.clear();
    unlocked.clear();
    settings->loadListIndices(copy, checked, expanded, unlocked);
    QVERIFY(checked.contains(10) && checked.contains(20));
    QCOMPARE(expanded, QList<int>{2});
    QCOMPARE(unlocked, QList<int>{10});
    window.applySavedProjectSettings(copy);
    QVERIFY(window.m_buttonGroup->button(20)->isChecked());
    QVERIFY(!window.m_lockButtonGroup->button(10)->isChecked());
    window.close();

    MyWindow reopened;
    QCOMPARE(wm->currentProjectName(), copy);
    QCOMPARE(reopened.m_flowchartModeActive, chart);
    if (chart) reopened.m_viewModeToggleButton->click();
    QVERIFY(reopened.m_expandButtonGroup->button(2)->isChecked());
    QVERIFY(reopened.m_buttonGroup->button(10)->isChecked());
    QVERIFY(reopened.m_buttonGroup->button(20)->isChecked());
    QVERIFY(!reopened.m_lockButtonGroup->button(10)->isChecked());
    QVERIFY(reopened.m_lockButtonGroup->button(20)->isChecked());
  }

  void reuseDeletedIds_data() {
    QTest::addColumn<bool>("saveDeletion");
    QTest::newRow("replace before saving") << false;
    QTest::newRow("save deletion first") << true;
  }

  // The editor allocates IDs from the remaining workflows and groups. A
  // replacement can get exactly the IDs of a checked, unlocked workflow
  // and its expanded group, even within one edit of Project Settings.
  void reuseDeletedIds() {
    QFETCH(bool, saveDeletion);
    auto* wm = WorkflowManager::instance();
    wm->switchCurrentProject("A");
    auto groups = wm->flowGroupInfos();
    FlowGroupInfo group;
    group.idName = "Check";
    groups.insert(3, group);
    Workflow keep = wm->getWorkflow(0);
    Workflow replace{keep.workflowType + 1, 3, "Check", Qt::white};
    wm->setFlowGroupInfos(groups);
    wm->setWorkflows({keep, replace});
    const QString project = saveDeletion ? "twoSaves" : "oneSave";
    QVERIFY(wm->saveProject(project));
    wm->switchCurrentProject(project);
    UserSettings::instance()->saveLeftPanelFlowchartMode(false);
    MyWindow window;
    window.m_expandButtonGroup->button(3)->click();
    window.m_buttonGroup->button(keep.workflowType)->click();
    window.m_buttonGroup->button(replace.workflowType)->click();
    window.m_lockButtonGroup->button(replace.workflowType)->click();
    window.m_viewModeToggleButton->click();

    refreshTmpSettingsFromProject();
    tmpSettings.removeWorkflowAt(1);
    tmpSettings.takeFlowGroup(3);
    if (saveDeletion) {
      QVERIFY(saveTmpSettingsToProject(nullptr, project));
      window.applySavedProjectSettings(project);
      refreshTmpSettingsFromProject();
    }
    tmpSettings.flowGroupInfos.insert(3, group);
    replace.name = "Replacement";
    tmpSettings.workflows.append(replace);
    QVERIFY(saveTmpSettingsToProject(nullptr, project));
    window.applySavedProjectSettings(project);
    window.m_viewModeToggleButton->click();
    QVERIFY(window.m_buttonGroup->button(keep.workflowType)->isChecked());
    QVERIFY(!window.m_buttonGroup->button(replace.workflowType)->isChecked());
    QVERIFY(
        window.m_lockButtonGroup->button(replace.workflowType)->isChecked());
    QVERIFY(!window.m_expandButtonGroup->button(3)->isChecked());
  }
};

QTEST_MAIN(WorkflowPanelTest)
#include "workflowpanel_test.moc"
