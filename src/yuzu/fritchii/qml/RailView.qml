// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The bar on top of every page but the home screen, which draws the same one over its picture.
Rectangle {
    color: Theme.rail
    TopNav { anchors.fill: parent }
}
