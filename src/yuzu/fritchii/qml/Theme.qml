pragma Singleton
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

QtObject {
    readonly property color ground: "#0c0d0f"
    readonly property color rail: "#0c0d0f"
    readonly property color surface: "#16181b"
    readonly property color raised: "#212429"
    readonly property color line: "#24272c"
    readonly property color lineStrong: "#343840"
    readonly property color text: "#ececf1"
    readonly property color textSoft: "#c9ccd1"
    readonly property color textMuted: "#a2a6ad"
    readonly property color textFaint: "#8e939b"
    // White and greys (owner 2026-12-27; violet before): the colour comes from the pictures.
    readonly property color accent: "#ececf1"
    readonly property color accentHover: "#ffffff"
    readonly property color accentInk: "#0c0d0f"
    readonly property color accentSoft: "#26292f"
    readonly property color accentLine: "#4a4f57"
    readonly property color accentText: "#ececf1"
    readonly property color good: "#6ee7a0"
    readonly property color goodSoft: "#13251b"
    readonly property color warn: "#fcd34d"
    readonly property color danger: "#fca5a5"
    readonly property string font: "Inter"
    readonly property int radius: 14
    readonly property int fast: 140

    readonly property var icons: ({
        home: "M3 11l9-7 9 7v9a1 1 0 0 1-1 1h-5v-6H9v6H4a1 1 0 0 1-1-1z",
        globe: "M21 12a9 9 0 1 1-18 0a9 9 0 1 1 18 0zM3 12h18M12 3a14 14 0 0 1 0 18a14 14 0 0 1 0-18z",
        sliders: "M4 21v-7M4 10V3M12 21v-9M12 8V3M20 21v-5M20 12V3M1 14h6M9 8h6M17 16h6",
        help: "M21 12a9 9 0 1 1-18 0a9 9 0 1 1 18 0zM9.5 9a2.5 2.5 0 1 1 3.5 2.3c-.6.3-1 .9-1 1.6V14M12 17.5h.01",
        search: "M18 11a7 7 0 1 1-14 0a7 7 0 1 1 14 0zM20 20l-3.5-3.5",
        play: "M7 4.5v15l12-7.5z",
        check: "M5 12.5l4.5 4.5L19 7",
        plus: "M12 5v14M5 12h14",
        chevron: "M6 9l6 6 6-6",
        undo: "M9 14L4 9l5-5M4 9h10a6 6 0 0 1 0 12h-3",
        lock: "M7 11V7a5 5 0 0 1 10 0v4M5 11h14v10H5z",
        spark: "M12 3v4M12 17v4M3 12h4M17 12h4M5.6 5.6l2.8 2.8M15.6 15.6l2.8 2.8M5.6 18.4l2.8-2.8M15.6 8.4l2.8-2.8",
        folder: "M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z",
        eye: "M2 12s3.5-7 10-7 10 7 10 7-3.5 7-10 7S2 12 2 12zM15 12a3 3 0 1 1-6 0a3 3 0 1 1 6 0z",
        wrench: "M14.7 6.3a4 4 0 0 0-5.4 5.4L3 18l3 3 6.3-6.3a4 4 0 0 0 5.4-5.4l-2.5 2.5-2.4-.6-.6-2.4z",
        back: "M15 18l-6-6 6-6",
        next: "M9 6l6 6-6 6",
        pause: "M8 5v14M16 5v14",
        camera: "M4 8h3l2-3h6l2 3h3v11H4zM15.5 13a3.5 3.5 0 1 1-7 0a3.5 3.5 0 1 1 7 0z",
        expand: "M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5",
        shrink: "M9 4v5H4M15 4v5h5M9 20v-5H4M15 20v-5h5",
        chart: "M3 3v18h18M7 15l4-4 3 3 5-6",
        restart: "M4 12a8 8 0 1 0 2.3-5.6M4 4v5h5",
        leave: "M15 4h4v16h-4M10 8l-4 4 4 4M6 12h10",
        image: "M4 5h16v14H4zM4 16l5-5 4 4 2.5-2.5L20 17M15.5 9h.01",
        dots: "M5 12h.01M12 12h.01M19 12h.01",
        close: "M6 6l12 12M18 6L6 18",
        list: "M4 6h16M4 12h16M4 18h16",
        grid: "M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4zM14 14h6v6h-6z",
        menu: "M4 7h16M4 12h16M4 17h16"
    })
}
