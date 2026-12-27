import QtQuick as Q

// The lower part of one of Nina's pictures going into the ground of the theme (ivx-docs IVX-HMI-DAY v0.1 §3a, as its prototype
// has it under her picture): from the ground not seen at its top to the ground whole at 62 % of its height, whole below that. Put it
// over the picture's bottom edge; its height is the band's. Frame.qml has it over a scene. Not for plugins (tests/catalog/lint.py).
Q.Rectangle {
    gradient: Q.Gradient {
        Q.GradientStop { position: 0; color: Look.clear }
        Q.GradientStop { position: 0.62; color: Look.ground }
        Q.GradientStop { position: 1; color: Look.ground }
    }
}
