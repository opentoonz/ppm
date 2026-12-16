#pragma once

#include <QProxyStyle>

// 表やリストのセルの幅（sizeHint）が、文字を描く範囲に足りるようにするスタイル。
// Qt 6.12.1 の windows11 スタイルでは、セルの中で文字を描く範囲
// （SE_ItemViewItemText）が以前より狭くなったのに、セルの幅の計算はそのままのため、
// 「中身に合わせる」（ResizeToContents）列でも文字が "..." と省略されてしまう。
// セルの幅を計算するときに、文字を描く範囲で足りない分だけ幅を足す。
// 足りているスタイルでは何もしない。
// また、セルに埋め込んだウィジェット（setCellWidget）も、この範囲に合わせて置かれる
// ため、ウィジェットの推奨サイズに合わせた列でも、ボタンの文字などが見切れてしまう。
// 文字のないセルでは、この範囲をセル全体にする（Qt 6.8 と同じ）
class ItemViewTextFitStyle : public QProxyStyle {
public:
  using QProxyStyle::QProxyStyle;

  QSize sizeFromContents(ContentsType type, const QStyleOption* option,
                         const QSize& contentsSize,
                         const QWidget* widget) const override;
  QRect subElementRect(SubElement element, const QStyleOption* option,
                       const QWidget* widget) const override;
};
