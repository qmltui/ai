pragma ComponentBehavior: Bound

import QmlTui
import QmlTui.AI

RowLayout {
    id: root

    property AiSession session: null
    property ArtifactView artifact: null
    property ArtifactGenerator generator: null

    readonly property string stateGlyph: {
        if (root.generator) {
            if (root.generator.state === ArtifactGenerator.Healing)
                return "⟳";
            if (root.generator.state === ArtifactGenerator.Generating || root.generator.state === ArtifactGenerator.Compiling)
                return "◌";
            if (root.generator.state === ArtifactGenerator.Failed)
                return "✕";
            if (root.generator.state === ArtifactGenerator.Ready)
                return "✓";
        }
        if (root.session && root.session.busy)
            return "◌";
        if (root.artifact) {
            if (root.artifact.status === ArtifactView.Ready)
                return "✓";
            if (root.artifact.status === ArtifactView.Error)
                return "✕";
        }
        return "○";
    }

    readonly property string stateLabel: {
        if (root.generator) {
            if (root.generator.state === ArtifactGenerator.Healing)
                return "Healing " + root.generator.healAttempts + "/" + root.generator.maxRetries;
            if (root.generator.state === ArtifactGenerator.Generating)
                return "Generating";
            if (root.generator.state === ArtifactGenerator.Compiling)
                return "Compiling";
            if (root.generator.state === ArtifactGenerator.Failed)
                return "Failed";
            if (root.generator.state === ArtifactGenerator.Ready) {
                const ms = root.artifact ? root.artifact.compileTimeMs : 0;
                const healSuffix = root.generator.healAttempts > 0 ? (" · healed x" + root.generator.healAttempts) : "";
                return "Ready " + ms + "ms" + healSuffix;
            }
        }
        if (root.session && root.session.busy)
            return "Streaming";
        if (root.artifact && root.artifact.status === ArtifactView.Ready)
            return "Ready " + root.artifact.compileTimeMs + "ms";
        if (root.artifact && root.artifact.status === ArtifactView.Error)
            return "Error";
        return "Idle";
    }

    readonly property color badgeColor: {
        if (root.generator && root.generator.state === ArtifactGenerator.Healing)
            return "ansi:yellow";
        if ((root.generator && root.generator.state === ArtifactGenerator.Failed) || (root.artifact && root.artifact.status === ArtifactView.Error))
            return "ansi:red";
        if ((root.generator && root.generator.state === ArtifactGenerator.Ready) || (root.artifact && root.artifact.status === ArtifactView.Ready))
            return "ansi:brightgreen";
        if (root.session && root.session.busy)
            return "ansi:cyan";
        return "default";
    }

    readonly property string tokenLabel: {
        if (!root.session || root.session.totalTokens <= 0)
            return "";
        return " · " + root.session.totalTokens + " tok";
    }

    spacing: 1
    implicitHeight: 1

    Text {
        text: root.stateGlyph + " " + root.stateLabel
        bold: true
        color: root.badgeColor
        clip: true
    }

    Text {
        visible: root.tokenLabel.length > 0
        text: root.tokenLabel
        dim: true
        clip: true
    }
}
