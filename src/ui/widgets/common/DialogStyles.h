#ifndef DIALOGSTYLES_H
#define DIALOGSTYLES_H

#include <QString>

namespace DialogStyles {

inline QString darkFormDialogStyleSheet() {
  return QStringLiteral(R"(
    QDialog[darkFormDialog="true"] {
      background-color: #191D24;
      color: #FFFFFF;
    }

    QWidget[scheduleCard="true"] {
      background-color: #1F232C;
      border: 1px solid #2D3340;
      border-radius: 10px;
    }

    QLabel {
      color: #FFFFFF;
      background-color: transparent;
    }

    QLabel[pageTitle="true"] {
      font-size: 13.5pt;
      font-weight: bold;
    }

    QDateEdit, QTimeEdit, QSpinBox {
      background-color: #2D3340;
      color: #FFFFFF;
      border: 1px solid #3E4A5E;
      border-radius: 7px;
      padding: 4px 10px;
    }

    QDateEdit:focus, QTimeEdit:focus, QSpinBox:focus {
      border: 1px solid #FFA60A;
    }

    QDateEdit::drop-down {
      subcontrol-origin: padding;
      subcontrol-position: top right;
      width: 28px;
      border-left: 1px solid #1F232C;
    }

    QDateEdit::down-arrow {
      image: url(":/images/icons/arrow-down.svg");
      width: 10px;
      height: 10px;
    }

    QTimeEdit::up-button, QTimeEdit::down-button,
    QSpinBox::up-button, QSpinBox::down-button {
      subcontrol-origin: border;
      width: 22px;
      border: none;
      background-color: transparent;
    }

    QTimeEdit::up-button, QSpinBox::up-button {
      subcontrol-position: top right;
      border-top-right-radius: 7px;
    }

    QTimeEdit::down-button, QSpinBox::down-button {
      subcontrol-position: bottom right;
      border-bottom-right-radius: 7px;
    }

    QTimeEdit::up-button:hover, QTimeEdit::down-button:hover,
    QSpinBox::up-button:hover, QSpinBox::down-button:hover {
      background-color: #1F232C;
    }

    QTimeEdit::up-arrow, QSpinBox::up-arrow {
      image: url(":/images/icons/arrow-up.svg");
      width: 8px;
      height: 8px;
    }

    QTimeEdit::down-arrow, QSpinBox::down-arrow {
      image: url(":/images/icons/arrow-down.svg");
      width: 8px;
      height: 8px;
    }

    QCalendarWidget QWidget {
      background-color: #1F232C;
      color: #FFFFFF;
    }

    QCalendarWidget QToolButton {
      background-color: #2D3340;
      color: #FFFFFF;
      border-radius: 5px;
      padding: 4px 8px;
    }

    QCalendarWidget QAbstractItemView:enabled {
      background-color: #191D24;
      color: #FFFFFF;
      selection-background-color: #FFA60A;
      selection-color: #000000;
    }

    QPushButton {
      background-color: #2D3340;
      color: #FFFFFF;
      border: none;
      border-radius: 7px;
      padding: 6px 16px;
      font-weight: bold;
    }

    QPushButton:hover {
      background-color: #3E4A5E;
    }

    QPushButton[primaryAction="true"] {
      background-color: #FFA60A;
      color: #000000;
    }

    QPushButton[primaryAction="true"]:hover {
      background-color: #CA8102;
    }
  )");
}

} // namespace DialogStyles

#endif // DIALOGSTYLES_H
