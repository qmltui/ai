#include "ArtifactCatalog.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace qmltui::ai {

namespace {

const QMap<QString, QString>& builtinCatalog() {
    static const QMap<QString, QString> kEntries = {
        {QStringLiteral("Item"),
         QStringLiteral(
             "Item (QmlTui): Base visual container. Integer cell geometry: x, y, width, height, "
             "implicitWidth, implicitHeight, visible, enabled, focus, activeFocus, clip, padding, "
             "anchors.{fill,left,right,top,bottom,centerIn,margins}.\n"
             "Example:\n"
             "Item {\n"
             "    anchors.fill: parent\n"
             "    Text { anchors.centerIn: parent; text: \"Hello\" }\n"
             "}")},
        {QStringLiteral("Rectangle"),
         QStringLiteral(
             "Rectangle (QmlTui): Filled/bordered box. Properties: color (fill color), "
             "border.style (Border.None | Border.Single | Border.Double | Border.Rounded | "
             "Border.Ascii), border.color. Visible border automatically adds 1-cell inner padding. "
             "NOTE: Rectangle has NO border.width or radius.\n"
             "Example:\n"
             "Rectangle {\n"
             "    border.style: Border.Rounded\n"
             "    border.color: \"ansi:cyan\"\n"
             "    Text { anchors.fill: parent; text: \"Box\" }\n"
             "}")},
        {QStringLiteral("Panel"),
         QStringLiteral(
             "Panel (QmlTui.Controls): Bordered Rectangle with border header/footer Item slots: "
             "title (Item), titleTrailing (Item), footer (Item), footerTrailing (Item), "
             "titleAlignment, border.style, border.color, color.\n"
             "Example:\n"
             "Panel {\n"
             "    anchors.fill: parent\n"
             "    border.style: Border.Rounded\n"
             "    border.color: \"ansi:cyan\"\n"
             "    title: Text { text: \" Status \"; bold: true; color: \"ansi:brightcyan\" }\n"
             "    ColumnLayout { anchors.fill: parent; Text { text: \"OK\" } }\n"
             "}")},
        {QStringLiteral("Text"),
         QStringLiteral(
             "Text (QmlTui): Character-cell text. Properties: text, color, backgroundColor, bold, "
             "italic, underline, dim, wrapMode (Text.NoWrap | Text.WordWrap | Text.WrapAnywhere | "
             "Text.Wrap), clip (bool — Text has NO elide property), horizontalAlignment "
             "(Qt.AlignLeft | Qt.AlignHCenter | Qt.AlignRight).\n"
             "Example:\n"
             "Text { text: \"Healthy\"; bold: true; color: \"ansi:green\"; clip: true }")},
        {QStringLiteral("ColumnLayout"),
         QStringLiteral(
             "ColumnLayout / RowLayout / GridLayout (QmlTui): Flex cell layouts using attached "
             "Layout.fillWidth, Layout.fillHeight, Layout.preferredWidth, Layout.preferredHeight, "
             "Layout.minimumWidth, Layout.minimumHeight, Layout.maximumWidth, "
             "Layout.maximumHeight. "
             "Never combine anchors on a direct child of a Layout.\n"
             "Example:\n"
             "ColumnLayout {\n"
             "    anchors.fill: parent\n"
             "    spacing: 1\n"
             "    Text { Layout.fillWidth: true; text: \"Header\" }\n"
             "    Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; border.style: "
             "Border.Single }\n"
             "}")},
        {QStringLiteral("RowLayout"),
         QStringLiteral(
             "RowLayout (QmlTui): Horizontal flex layout. Properties: spacing (int cells). "
             "Children use Layout.fillWidth, Layout.preferredWidth, Layout.fillHeight.")},
        {QStringLiteral("Button"),
         QStringLiteral(
             "Button (QmlTui.Controls): Clickable/keyboard-activatable button. Properties: text, "
             "enabled, color, textColor, borderColor, checkable, checked. Signal: clicked(). "
             "Default bordered height is 3 rows; for compact 1-row inline buttons set "
             "`Layout.preferredHeight: 1; topPadding: 0; bottomPadding: 0`.\n"
             "Example:\n"
             "Button {\n"
             "    text: \"Refresh\"\n"
             "    onClicked: artifactHost.emitAction(\"refresh\", ({}))\n"
             "}")},
        {QStringLiteral("Slider"),
         QStringLiteral(
             "Slider (QmlTui.Controls): Interactive numeric range control. Properties: from (0), "
             "to "
             "(100), value, stepSize (1), showValue (bool), textColor. Handler: onValueChanged.\n"
             "Example:\n"
             "Slider {\n"
             "    Layout.fillWidth: true\n"
             "    from: 0; to: 100; stepSize: 5; value: 75\n"
             "}")},
        {QStringLiteral("ProgressBar"),
         QStringLiteral(
             "ProgressBar (QmlTui.Controls): Single-row progress meter. Properties: from (0), "
             "to (1), value, color, trackColor, showBrackets (bool), showPercentage (bool), "
             "style (\"block\" | \"ascii\").")},
        {QStringLiteral("CheckBox"),
         QStringLiteral("CheckBox (QmlTui.Controls): Toggle box. Properties: text, checked. "
                        "Signal: toggled().")},
        {QStringLiteral("ComboBox"),
         QStringLiteral(
             "ComboBox (QmlTui.Controls): Dropdown selector. Properties: model (array or model), "
             "currentIndex, currentText. Signal: activated(index).")},
        {QStringLiteral("TabBar"),
         QStringLiteral(
             "TabBar (QmlTui.Controls): Tab strip. Properties: tabs (string array), currentIndex. "
             "Does NOT expose Rectangle.border — wrap in Rectangle/Panel if bordered.")},
        {QStringLiteral("TextInput"),
         QStringLiteral(
             "TextInput (QmlTui): Single-line editable input. Properties: text, placeholderText, "
             "focus, readOnly, height: 1. Signal: accepted().")},
        {QStringLiteral("ListView"),
         QStringLiteral("ListView (QmlTui): Scrollable vertical list. Always use `pragma "
                        "ComponentBehavior: Bound` "
                        "and declare `required property` in delegates for every model role (plus "
                        "`required property int index`).\n"
                        "Example:\n"
                        "ListView {\n"
                        "    Layout.fillWidth: true\n"
                        "    Layout.fillHeight: true\n"
                        "    model: servicesModel\n"
                        "    delegate: RowLayout {\n"
                        "        required property string name\n"
                        "        required property string status\n"
                        "        width: parent ? parent.width : 40\n"
                        "        height: 1\n"
                        "        Text { Layout.fillWidth: true; text: name; clip: true }\n"
                        "        Text { text: status; color: status === \"OK\" ? \"ansi:green\" : "
                        "\"ansi:red\" }\n"
                        "    }\n"
                        "}")},
        {QStringLiteral("TableView"),
         QStringLiteral(
             "TableView (QmlTui): Virtualized grid table backed by QAbstractItemModel or JS array "
             "of row maps (e.g. `datasets.rows(name)`). Does NOT have Rectangle `border`; use "
             "showOuterBorder, showColumnGrid, showRowGrid, alternatingRows, stretchLastColumn, "
             "gridStyle (TableView.Single | Double | Ascii), headerColor, headerBackgroundColor, "
             "columns: [{ title, key, width, align }].\n"
             "Example:\n"
             "TableView {\n"
             "    Layout.fillWidth: true; Layout.preferredHeight: 8\n"
             "    showOuterBorder: false; alternatingRows: true\n"
             "    columns: datasets.tableColumns(\"features\")\n"
             "    model: datasets.rows(\"features\")\n"
             "}")},
        {QStringLiteral("Sparkline"),
         QStringLiteral(
             "Sparkline (QmlTui.Controls): Compact inline block-bar sparkline. Properties: values "
             "(number array), from, to, filled (bool), color, backgroundColor. No Rectangle "
             "border.")},
        {QStringLiteral("ChartView"),
         QStringLiteral(
             "ChartView (QmlTui.Charts — requires `import QmlTui.Charts`): Subpixel "
             "Braille/HalfBlock Cartesian chart with dual-Y and picking support. "
             "Properties: title, titleColor, renderMode (ChartView.Braille | ChartView.HalfBlock), "
             "gridStyle (ChartView.NoGrid | ChartView.Dots | ChartView.Lines), axisX (ValueAxis or "
             "CategoryAxis { categories: [...] }), axisY (ValueAxis { title, min, max, tickCount, "
             "suffix }), axisYRight (optional second ValueAxis for dual-scale plots). "
             "Children:\n"
             "- LineSeries { name, color, visible, axisY, values: [...] or points: [{x, y}] }\n"
             "- AreaSeries { name, color, fillStyle: AreaSeries.Solid | AreaSeries.Dithered, "
             "values: [...] or points: [{x, y}] }\n"
             "- ScatterSeries { name, color, markerStyle: ScatterSeries.Dot | Cross | Glyph, "
             "markerGlyph, points: [{x, y}] }\n"
             "- BarSeries { mode: BarSeries.Grouped | BarSeries.Stacked; BarSet { label, color, "
             "values: [...] } }\n"
             "- ReferenceLine { value, axis, label, color, dashed }\n"
             "Methods: pick(cellX, cellY) -> ChartHit { valid, seriesName, index, x, y }.\n"
             "Example (dual-Y curves):\n"
             "ChartView {\n"
             "    Layout.fillWidth: true; Layout.preferredHeight: 11\n"
             "    axisY: ValueAxis { title: \"Loss\"; min: 0; max: 1.5 }\n"
             "    axisYRight: ValueAxis { id: accAxis; title: \"Acc\"; min: 0; max: 100; suffix: "
             "\"%\" }\n"
             "    LineSeries { name: \"Val Loss\"; color: \"#fbbf24\"; values: [1.2, 0.8, 0.4] }\n"
             "    LineSeries { name: \"Acc\"; axisY: accAxis; color: \"#34d399\"; values: [55, 78, "
             "91] }\n"
             "}")},
        {QStringLiteral("Gauge"),
         QStringLiteral(
             "Gauge (QmlTui.Charts — requires `import QmlTui.Charts`): 1/8-cell linear meter. "
             "Properties: value, min, max, label, unit, decimals, showValue, showScale, "
             "thresholdMode (Gauge.Solid | Gauge.Zoned), warningThreshold, dangerThreshold, "
             "targetValue, color, warningColor, dangerColor, trackColor. "
             "(NOTE: use `dangerThreshold`, NOT `criticalThreshold`.)\n"
             "Example:\n"
             "Gauge {\n"
             "    width: parent.width; height: 1\n"
             "    label: \"CPU\"; unit: \"%\"; min: 0; max: 100; value: 64\n"
             "    warningThreshold: 70; dangerThreshold: 90\n"
             "}")},
        {QStringLiteral("MdBlock"),
         QStringLiteral(
             "MdBlock / MdView (QmlTui.Markdown — requires QmlTui.Markdown in allowedImports): "
             "MdBlock { width: parent.width; markdown: \"**Bold**\" } or MdView { document: MdDoc "
             "{ text: ... } }.")},
    };
    return kEntries;
}

} // namespace

void ArtifactCatalog::registerEntry(const QString& typeName, const QString& documentation) {
    if (typeName.trimmed().isEmpty()) return;
    m_customEntries.insert(typeName.trimmed(), documentation);
}

void ArtifactCatalog::clearCustomEntries() {
    m_customEntries.clear();
}

QString ArtifactCatalog::lookup(const QString& typeName) const {
    const QString key = typeName.trimmed();
    if (m_customEntries.contains(key)) return m_customEntries.value(key);
    for (auto it = m_customEntries.constBegin(); it != m_customEntries.constEnd(); ++it) {
        if (it.key().compare(key, Qt::CaseInsensitive) == 0) return it.value();
    }
    if (key.compare(QStringLiteral("all"), Qt::CaseInsensitive) == 0 ||
        key.compare(QStringLiteral("list"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("Available QmlTui types: ") + typeNames().join(QStringLiteral(", "));
    }
    return lookupBuiltin(key);
}

QStringList ArtifactCatalog::typeNames() const {
    QStringList names = builtinTypeNames();
    for (auto it = m_customEntries.constBegin(); it != m_customEntries.constEnd(); ++it) {
        if (!names.contains(it.key())) names.append(it.key());
    }
    names.sort(Qt::CaseInsensitive);
    return names;
}

QString ArtifactCatalog::lookupBuiltin(const QString& typeName) {
    const QString key = typeName.trimmed();
    const auto& map = builtinCatalog();
    if (key.isEmpty() || key.compare(QStringLiteral("all"), Qt::CaseInsensitive) == 0 ||
        key.compare(QStringLiteral("list"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("Available QmlTui types: ") +
               builtinTypeNames().join(QStringLiteral(", "));
    }
    if (map.contains(key)) return map.value(key);
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
        if (it.key().compare(key, Qt::CaseInsensitive) == 0) return it.value();
    }
    // Map QmlTui.Charts child types directly to the ChartView entry so models
    // don't burn an extra round-trip when looking up BarSeries/Axis/etc.
    static const QStringList kChartAliases = {
        QStringLiteral("BarSeries"),     QStringLiteral("BarSet"),
        QStringLiteral("LineSeries"),    QStringLiteral("AreaSeries"),
        QStringLiteral("ScatterSeries"), QStringLiteral("CategoryAxis"),
        QStringLiteral("ValueAxis"),     QStringLiteral("ReferenceLine"),
    };
    for (const QString& alias : kChartAliases) {
        if (alias.compare(key, Qt::CaseInsensitive) == 0) {
            return map.value(QStringLiteral("ChartView"));
        }
    }
    if (key.compare(QStringLiteral("MdView"), Qt::CaseInsensitive) == 0 ||
        key.compare(QStringLiteral("MdDoc"), Qt::CaseInsensitive) == 0) {
        return map.value(QStringLiteral("MdBlock"));
    }
    return QStringLiteral("No catalog entry for '%1'. Available types: %2")
        .arg(key, builtinTypeNames().join(QStringLiteral(", ")));
}

QStringList ArtifactCatalog::builtinTypeNames() {
    QStringList names = builtinCatalog().keys();
    names.sort(Qt::CaseInsensitive);
    return names;
}

QString ArtifactCatalog::compactSystemPrompt(const QStringList& allowedImports,
                                             const QVariantMap& contextSchema,
                                             const QString& extraInstructions) {
    QString out =
        QStringLiteral(
            "You generate live, interactive QmlTui terminal UI artifacts using the "
            "`render_artifact` "
            "tool (and `lookup_qmltui_api` whenever unsure of a control's properties).\n"
            "\n"
            "STRICT QmlTui RULES:\n"
            "1. NEVER import QtQuick or QtQuick.*. Allowed imports: %1.\n"
            "2. Always begin with `pragma ComponentBehavior: Bound`.\n"
            "3. Root element MUST be a visual Item (`ColumnLayout`, `RowLayout`, `Column`, "
            "`Panel`, "
            "`Rectangle`, or `Item`); NEVER instantiate `Terminal` or call "
            "`Qt.quit()`/`Qt.exit()`.\n"
            "4. All geometry (`width`, `height`, `spacing`, `padding`, `margins`) is integer "
            "character cells (e.g. `spacing: 1`, `padding: 1`, `height: 1`). Never use pixel "
            "values "
            "like 16 or 24. Choose borderless layouts or `Panel`/bordered cards according to what "
            "fits the content best, and avoid redundant nested borders.\n"
            "5. Colors use CSS names, `#rrggbb`, `\"default\"`, or ANSI tokens (`\"ansi:cyan\"`, "
            "`\"ansi:brightgreen\"`, `\"ansi:yellow\"`, `\"ansi:red\"`).\n"
            "6. `Rectangle` and `Panel` use `border.style: "
            "Border.Single|Rounded|Double|Ascii|None` and "
            "`border.color` (NO `border.width`, NO `radius`). `Text` has `clip: true` (NO "
            "`elide`).\n"
            "7. Delegates in `ListView` MUST declare `required property` for each model role "
            "read.\n"
            "8. To trigger host actions from buttons/controls, call `artifactHost.emitAction(name, "
            "payload)`.\n"
            "9. If `render_artifact` returns compilation or runtime errors, fix them immediately "
            "and "
            "call `render_artifact` again.")
            .arg(allowedImports.join(QStringLiteral(", ")));

    if (!contextSchema.isEmpty()) {
        const QString schemaJson =
            QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(contextSchema))
                                  .toJson(QJsonDocument::Indented));
        out +=
            QStringLiteral("\n\nAVAILABLE CONTEXT DATA (bound in QML root scope):\n") + schemaJson;
    }

    if (!extraInstructions.trimmed().isEmpty()) {
        out += QStringLiteral("\n\nHOST INSTRUCTIONS:\n") + extraInstructions.trimmed();
    }

    return out;
}

QString ArtifactCatalog::hintForDiagnostics(const QVariantList& errors) {
    QStringList hints;
    QString combined;
    for (const QVariant& item : errors) {
        combined += item.toMap().value(QStringLiteral("message")).toString() + QLatin1Char('\n');
    }

    if (combined.contains(QStringLiteral("QtQuick"), Qt::CaseInsensitive)) {
        hints.append(QStringLiteral(
            "- Replace `import QtQuick*` with `import QmlTui` and `import QmlTui.Controls`."));
    }
    if (combined.contains(QStringLiteral("elide"), Qt::CaseInsensitive)) {
        hints.append(QStringLiteral("- `qmltui::Text` has no `elide` property; use `clip: true`."));
    }
    if (combined.contains(QStringLiteral("border.width"), Qt::CaseInsensitive) ||
        combined.contains(QStringLiteral("radius"), Qt::CaseInsensitive)) {
        hints.append(QStringLiteral(
            "- `qmltui::Rectangle` uses `border.style: Border.Rounded` and `border.color` (no "
            "`border.width` or `radius`)."));
    }
    if (combined.contains(QStringLiteral("Terminal"), Qt::CaseInsensitive)) {
        hints.append(QStringLiteral("- Use `Panel`, `Rectangle`, `ColumnLayout`, or `Item` as the "
                                    "root — never `Terminal`."));
    }
    if (combined.contains(QStringLiteral("non-existent property"), Qt::CaseInsensitive) ||
        combined.contains(QStringLiteral("is not a type"), Qt::CaseInsensitive)) {
        hints.append(QStringLiteral("- Call `lookup_qmltui_api(typeName)` to verify exact QmlTui "
                                    "type and property names."));
    }
    return hints.join(QLatin1Char('\n'));
}

} // namespace qmltui::ai
