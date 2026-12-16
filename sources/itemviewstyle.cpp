#include "itemviewstyle.h"

#include <QStyleOptionViewItem>
#include <QFontMetrics>

QSize ItemViewTextFitStyle::sizeFromContents(ContentsType type,
                                             const QStyleOption* option,
                                             const QSize& contentsSize,
                                             const QWidget* widget) const {
  QSize size =
      QProxyStyle::sizeFromContents(type, option, contentsSize, widget);
  if (type != CT_ItemViewItem) return size;
  const auto* vopt = qstyleoption_cast<const QStyleOptionViewItem*>(option);
  if (!vopt || !(vopt->features & QStyleOptionViewItem::HasDisplay) ||
      vopt->text.isEmpty())
    return size;

  // 計算した大きさのセルで、文字を描く範囲の幅
  QStyleOptionViewItem opt = *vopt;
  opt.rect                 = QRect(QPoint(0, 0), size);
  const int textAreaWidth =
      subElementRect(SE_ItemViewItemText, &opt, widget).width();

  // 文字を描くのに必要な幅。Qt は文字を描くときに、範囲の左右から
  // (PM_FocusFrameHMargin + 1) ずつ余白を取る（QCommonStyle と同じ計算）
  QString text = vopt->text;
  text.replace(QChar::LineSeparator, QChar('\n'));
  const QFontMetrics fm(vopt->font);
  int textWidth = 0;
  for (const QString& line : text.split(QChar('\n')))
    textWidth = qMax(textWidth, fm.horizontalAdvance(line));
  const int margin = pixelMetric(PM_FocusFrameHMargin, &opt, widget) + 1;
  const int needed = textWidth + 2 * margin;

  if (textAreaWidth < needed) size.rwidth() += needed - textAreaWidth;
  return size;
}

QRect ItemViewTextFitStyle::subElementRect(SubElement element,
                                           const QStyleOption* option,
                                           const QWidget* widget) const {
  if (element == SE_ItemViewItemText) {
    // 文字もアイコンもチェックボックスもないセル。表がセルに埋め込んだウィジェットを
    // 置くときに使うので、セル全体を返す
    const auto* vopt = qstyleoption_cast<const QStyleOptionViewItem*>(option);
    const QStyleOptionViewItem::ViewItemFeatures contents =
        QStyleOptionViewItem::HasDisplay | QStyleOptionViewItem::HasDecoration |
        QStyleOptionViewItem::HasCheckIndicator;
    if (vopt && !(vopt->features & contents)) return vopt->rect;
  }
  return QProxyStyle::subElementRect(element, option, widget);
}
