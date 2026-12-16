#include "itemviewstyle.h"

#include <QtTest>
#include <QApplication>
#include <QHeaderView>
#include <QPushButton>
#include <QStyleFactory>
#include <QStyleOptionViewItem>
#include <QTableWidget>

namespace {
// Exposes the protected helper that fills the view item option.
class ProbeTable : public QTableWidget {
public:
  using QTableWidget::initViewItemOption;
  using QTableWidget::QTableWidget;
};
}  // namespace

class ItemViewStyleTest : public QObject {
  Q_OBJECT
private slots:
  void resizeToContentsColumnFitsText_data() {
    QTest::addColumn<QString>("baseStyle");
    QTest::addColumn<QString>("text");
    // windows11 is the style PPM gets on Windows 11. The others check that the
    // proxy keeps any style consistent.
    for (const QString& style : {"windows11", "windowsvista", "fusion"}) {
      if (!QStyleFactory::keys().contains(style, Qt::CaseInsensitive)) continue;
      QTest::newRow(qPrintable(style + " ascii")) << style << "utikomi";
      QTest::newRow(qPrintable(style + " japanese"))
          << style << QString::fromUtf8("打ち込み素材");
      QTest::newRow(qPrintable(style + " short")) << style << "12";
    }
  }

  // A column sized to its contents must leave room for the whole text, after
  // the margins the style takes when it draws the text.
  void resizeToContentsColumnFitsText() {
    QFETCH(QString, baseStyle);
    QFETCH(QString, text);

    ItemViewTextFitStyle style(QStyleFactory::create(baseStyle));
    ProbeTable table(1, 2);
    table.setStyle(&style);
    table.horizontalHeader()->setSectionResizeMode(
        0, QHeaderView::ResizeToContents);
    table.horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table.setHorizontalHeaderLabels({"A", "B"});
    table.setItem(0, 0, new QTableWidgetItem(text));
    table.resize(400, 200);
    table.show();
    QVERIFY(QTest::qWaitForWindowExposed(&table));

    const QModelIndex index = table.model()->index(0, 0);
    QStyleOptionViewItem opt;
    table.initViewItemOption(&opt);
    opt.index = index;
    opt.rect  = table.visualRect(index);
    opt.text  = text;
    opt.features |= QStyleOptionViewItem::HasDisplay;
    const QRect textArea =
        style.subElementRect(QStyle::SE_ItemViewItemText, &opt, &table);
    const int margin =
        style.pixelMetric(QStyle::PM_FocusFrameHMargin, &opt, &table) + 1;
    const int available = textArea.width() - 2 * margin;
    const int textWidth = table.fontMetrics().horizontalAdvance(text);
    QVERIFY2(available >= textWidth,
             qPrintable(QString("text area %1px, text %2px")
                            .arg(available)
                            .arg(textWidth)));
    table.setStyle(nullptr);
  }

  void resizeToContentsColumnFitsCellWidget_data() {
    resizeToContentsColumnFitsText_data();
  }

  // A widget put into a cell (like the action buttons in the scene list) must
  // get at least the width it asks for in a column sized to its contents.
  void resizeToContentsColumnFitsCellWidget() {
    QFETCH(QString, baseStyle);
    QFETCH(QString, text);

    ItemViewTextFitStyle style(QStyleFactory::create(baseStyle));
    QTableWidget table(1, 2);
    table.setStyle(&style);
    table.horizontalHeader()->setSectionResizeMode(
        0, QHeaderView::ResizeToContents);
    table.horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table.setHorizontalHeaderLabels({"A", "B"});
    QPushButton* button = new QPushButton(text);
    button->setStyle(&style);
    table.setCellWidget(0, 0, button);
    table.resize(400, 200);
    table.show();
    QVERIFY(QTest::qWaitForWindowExposed(&table));

    QVERIFY2(button->width() >= button->sizeHint().width(),
             qPrintable(QString("button %1px, size hint %2px")
                            .arg(button->width())
                            .arg(button->sizeHint().width())));
    button->setStyle(nullptr);
    table.setStyle(nullptr);
  }
};

QTEST_MAIN(ItemViewStyleTest)
#include "itemviewstyle_test.moc"
