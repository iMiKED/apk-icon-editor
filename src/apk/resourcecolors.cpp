#include "resourceresolver.h"
#include <QDir>
#include <QFile>
#include <QThread>
#include <QXmlStreamReader>
#include <algorithm>
#include <array>

namespace {
constexpr int maxHops = 32;

QColor frameworkColor(const QString &name, int api)
{
    // AOSP frameworks/base/core/res/res/values/{colors,colors_holo}.xml.
    static const QHash<QString, QRgb> fixed {
        { "transparent", 0x00000000 }, { "white", 0xffffffff }, { "black", 0xff000000 },
        { "background_light", 0xffffffff }, { "background_dark", 0xff000000 },
        { "lighter_gray", 0xffdddddd }, { "darker_gray", 0xffaaaaaa },
        { "holo_blue_bright", 0xff00ddff }, { "holo_blue_light", 0xff33b5e5 },
        { "holo_blue_dark", 0xff0099cc }, { "holo_red_light", 0xffff4444 },
        { "holo_red_dark", 0xffcc0000 }, { "holo_green_light", 0xff99cc00 },
        { "holo_green_dark", 0xff669900 }, { "holo_orange_light", 0xffffbb33 },
        { "holo_orange_dark", 0xffff8800 }, { "holo_purple", 0xffaa66cc }
    };
    const auto color = fixed.constFind(name);
    if (color != fixed.cend()) return QColor::fromRgba(color.value());
    if ((api && api < 31) || !name.startsWith("system_")) return {};

    // API 34 semantic names encode the mode; do not infer it from the editor's theme.
    if ((!api || api >= 34) && !name.back().isDigit()) {
        static const QHash<QString, QRgb> roles {
            { "system_background_dark", 0x121318 }, { "system_background_light", 0xfaf8ff },
            { "system_error_container_dark", 0x93000a }, { "system_error_container_light", 0xffdad6 },
            { "system_error_dark", 0xffb4ab }, { "system_error_light", 0xba1a1a },
            { "system_on_background_dark", 0xe2e2e9 }, { "system_on_background_light", 0x1a1b20 },
            { "system_on_error_container_dark", 0xffdad6 }, { "system_on_error_container_light", 0x93000a },
            { "system_on_error_dark", 0x690005 }, { "system_on_error_light", 0xffffff },
            { "system_on_primary_container_dark", 0xd9e2ff }, { "system_on_primary_container_light", 0x2f4578 },
            { "system_on_primary_dark", 0x152e60 }, { "system_on_primary_fixed", 0x001945 },
            { "system_on_primary_fixed_variant", 0x2f4578 }, { "system_on_primary_light", 0xffffff },
            { "system_on_secondary_container_dark", 0xdce2f9 }, { "system_on_secondary_container_light", 0x404659 },
            { "system_on_secondary_dark", 0x2a3042 }, { "system_on_secondary_fixed", 0x151b2c },
            { "system_on_secondary_fixed_variant", 0x404659 }, { "system_on_secondary_light", 0xffffff },
            { "system_on_surface_dark", 0xe2e2e9 }, { "system_on_surface_light", 0x1a1b20 },
            { "system_on_surface_variant_dark", 0xc5c6d0 }, { "system_on_surface_variant_light", 0x44464f },
            { "system_on_tertiary_container_dark", 0xfdd7fa }, { "system_on_tertiary_container_light", 0x593d59 },
            { "system_on_tertiary_dark", 0x412742 }, { "system_on_tertiary_fixed", 0x2a122c },
            { "system_on_tertiary_fixed_variant", 0x593d59 }, { "system_on_tertiary_light", 0xffffff },
            { "system_outline_dark", 0x8f9099 }, { "system_outline_light", 0x757780 },
            { "system_outline_variant_dark", 0x44464f }, { "system_outline_variant_light", 0xc5c6d0 },
            { "system_primary_container_dark", 0x2f4578 }, { "system_primary_container_light", 0xd9e2ff },
            { "system_primary_dark", 0xb0c6ff }, { "system_primary_fixed", 0xd9e2ff },
            { "system_primary_fixed_dim", 0xb0c6ff }, { "system_primary_light", 0x475d92 },
            { "system_secondary_container_dark", 0x404659 }, { "system_secondary_container_light", 0xdce2f9 },
            { "system_secondary_dark", 0xc0c6dc }, { "system_secondary_fixed", 0xdce2f9 },
            { "system_secondary_fixed_dim", 0xc0c6dc }, { "system_secondary_light", 0x575e71 },
            { "system_surface_bright_dark", 0x38393f }, { "system_surface_bright_light", 0xfaf8ff },
            { "system_surface_container_dark", 0x1e1f25 }, { "system_surface_container_high_dark", 0x282a2f },
            { "system_surface_container_high_light", 0xe8e7ef }, { "system_surface_container_highest_dark", 0x33343a },
            { "system_surface_container_highest_light", 0xe2e2e9 }, { "system_surface_container_light", 0xeeedf4 },
            { "system_surface_container_low_dark", 0x1a1b20 }, { "system_surface_container_low_light", 0xf4f3fa },
            { "system_surface_container_lowest_dark", 0x0c0e13 }, { "system_surface_container_lowest_light", 0xffffff },
            { "system_surface_dark", 0x121318 }, { "system_surface_dim_dark", 0x121318 },
            { "system_surface_dim_light", 0xdad9e0 }, { "system_surface_light", 0xfaf8ff },
            { "system_surface_variant_dark", 0x44464f }, { "system_surface_variant_light", 0xe1e2ec },
            { "system_tertiary_container_dark", 0x593d59 }, { "system_tertiary_container_light", 0xfdd7fa },
            { "system_tertiary_dark", 0xe0bbdd }, { "system_tertiary_fixed", 0xfdd7fa },
            { "system_tertiary_fixed_dim", 0xe0bbdd }, { "system_tertiary_light", 0x725572 }
        };
        const auto role = roles.constFind(name);
        return role == roles.cend() ? QColor() : QColor::fromRgb(role.value());
    }

    // Use the unmodified system palette, not the desktop accent or a guessed wallpaper.
    static const QHash<QString, std::array<QRgb, 13>> palettes {
        { "system_accent1", { 0xffffff, 0xfefbff, 0xeef0ff, 0xd9e2ff, 0xb0c6ff, 0x94aae4,
                            0x7a90c8, 0x6076ac, 0x475d92, 0x2f4578, 0x152e60, 0x001945, 0x000000 } },
        { "system_accent2", { 0xffffff, 0xfefbff, 0xeef0ff, 0xdce2f9, 0xc0c6dc, 0xa4abc1,
                            0x8a90a5, 0x70778b, 0x575e71, 0x404659, 0x2a3042, 0x151b2c, 0x000000 } },
        { "system_accent3", { 0xffffff, 0xfffbff, 0xffebfa, 0xfdd7fa, 0xe0bbdd, 0xc3a0c1,
                            0xa886a6, 0x8c6d8c, 0x725572, 0x593d59, 0x412742, 0x2a122c, 0x000000 } },
        { "system_neutral1", { 0xffffff, 0xfefbff, 0xf1f0f7, 0xe2e2e9, 0xc6c6cd, 0xababb1,
                            0x909097, 0x76777d, 0x5d5e64, 0x45464c, 0x2f3036, 0x1a1b20, 0x000000 } },
        { "system_neutral2", { 0xffffff, 0xfefbff, 0xf0f0fa, 0xe1e2ec, 0xc5c6d0, 0xa9abb4,
                            0x8f9099, 0x757780, 0x5c5e67, 0x44464f, 0x2e3038, 0x191b23, 0x000000 } }
    };
    static const QStringList tones { "0", "10", "50", "100", "200", "300", "400", "500",
                                     "600", "700", "800", "900", "1000" };
    const auto palette = palettes.constFind(name.section('_', 0, -2));
    const auto tone = tones.indexOf(name.section('_', -1));
    if (palette == palettes.cend() || tone < 0) return {};
    return QColor::fromRgb(palette.value()[tone]);
}

QString frameworkItem(const QString &style, const QString &name)
{
    // Only the basic, statically defined Material colors from themes_material.xml.
    const bool light = style == "Theme.Material.Light" || style == "Theme.Material.Light.NoActionBar";
    if (!light && style != "Theme.Material" && style != "Theme.Material.NoActionBar") return {};
    if (name == "android:colorBackground") return light ? "#fafafa" : "#303030";
    if (name == "android:colorForeground") return light ? "#000000" : "#ffffff";
    if (name == "android:colorPrimary") return light ? "#f5f5f5" : "#212121";
    if (name == "android:colorPrimaryDark") return light ? "#757575" : "#000000";
    if (name == "android:colorAccent") return light ? "#008577" : "#80cbc4";
    if (name == "android:colorControlNormal") return "?android:attr/textColorSecondary";
    if (name == "android:colorControlActivated") return "?android:attr/colorAccent";
    if (name == "android:textColorPrimary") return light ? "#de000000" : "#ffffff";
    if (name == "android:textColorSecondary") return light ? "#8a000000" : "#b3ffffff";
    return {};
}

QString attributeName(QString key)
{
    if (key.startsWith('?')) key.remove(0, 1);
    if (key.startsWith("attr/")) key.remove(0, 5);
    if (key.startsWith("android:attr/")) key.remove(8, 5);
    return key;
}
}

QColor ResourceResolver::literalColor(QString text)
{
    if (text.startsWith('#') && text.size() == 5) {
        QString argb("#");
        for (const auto digit : text.mid(1)) argb += QString(2, digit);
        text = argb;
    }
    return QColor(text);
}

void ResourceResolver::loadStyles() const
{
    if (stylesLoaded || QThread::currentThread()->isInterruptionRequested()) return;
    for (const QString &path : styleFiles) {
        QFile file(path);
        if (!file.open(QFile::ReadOnly)) continue;
        QXmlStreamReader xml(&file);
        if (!xml.readNextStartElement() || xml.name() != QLatin1String("resources")) continue;
        const auto qualifiers = QFileInfo(path).dir().dirName().split('-').mid(1);
        while (xml.readNextStartElement()) {
            if (QThread::currentThread()->isInterruptionRequested()) {
                styles.clear();
                return;
            }
            if (xml.name() != QLatin1String("style")) {
                xml.skipCurrentElement();
                continue;
            }
            const auto attributes = xml.attributes();
            const auto name = attributes.value("name").toString();
            Style style;
            style.filePath = path;
            style.qualifiers = qualifiers;
            if (attributes.hasAttribute("parent"))
                style.parent = attributes.value("parent").toString().trimmed();
            else if (name.contains('.'))
                style.parent = name.section('.', 0, -2);
            while (xml.readNextStartElement()) {
                if (xml.name() == QLatin1String("item")) {
                    const QString key = attributeName(xml.attributes().value("name").toString());
                    style.items.insert(key, xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed());
                } else {
                    xml.skipCurrentElement();
                }
            }
            if (!name.isEmpty()) styles[name].append(style);
        }
    }
    stylesLoaded = true;
}

QString ResourceResolver::styleItem(QString style, const QString &name, Icon::Type type) const
{
    QSet<QString> seen;
    while (!style.isEmpty() && style != "@null" && seen.size() < maxHops) {
        if (style.startsWith("@android:style/") || style.startsWith("android:style/")) {
            const auto value = frameworkItem(style.section('/', 1), name);
            if (tracing && !value.isEmpty())
                diagnostics.add(ResourceDiagnostics::Resolved, style + " / " + name, value);
            return value;
        }
        if (style.startsWith("@style/")) style.remove(0, 7);
        if (seen.contains(style)) {
            if (tracing) diagnostics.add(ResourceDiagnostics::Cycle, "@style/" + style, name);
            return {};
        }
        seen.insert(style);
        loadStyles();
        const auto alias = bestAlias(ResourceRef("@style/" + style), type);
        if (!alias.isEmpty()) {
            style = alias;
            continue;
        }
        const auto variants = styles.constFind(style);
        if (variants == styles.cend()) return {};
        const auto &choices = variants.value();
        const auto selected = std::min_element(choices.cbegin(), choices.cend(), [&](const Style &a, const Style &b) {
            const int aScore = valueScore(a.qualifiers, type);
            const int bScore = valueScore(b.qualifiers, type);
            return aScore == bScore ? a.filePath < b.filePath : aScore < bScore;
        });
        trackResource(selected->filePath);
        const auto item = selected->items.constFind(name);
        if (tracing) {
            const QString key = "@style/" + style + " / " + name;
            if (item != selected->items.cend() || !selected->parent.isEmpty()) {
                const bool inherited = item == selected->items.cend();
                diagnostics.add(inherited ? ResourceDiagnostics::Inherited : ResourceDiagnostics::Selected, key,
                                sourcePath(selected->filePath) + " -> " + (inherited ? selected->parent : item.value()),
                                valueScore(selected->qualifiers, type));
                for (const auto &other : choices) {
                    if (&other != &*selected)
                        diagnostics.add(ResourceDiagnostics::Alternative, key, sourcePath(other.filePath),
                                        valueScore(other.qualifiers, type));
                }
            }
        }
        if (item != selected->items.cend()) return item.value();
        style = selected->parent;
    }
    return {};
}

QString ResourceResolver::styledAttribute(const QDomElement &node, const QString &name, Icon::Type type) const
{
    const QString key = "android:" + name;
    if (node.hasAttribute(key)) return node.attribute(key).trimmed();
    if (node.hasAttribute(name)) return node.attribute(name).trimmed();
    if (name == "drawable" || name == "src") {
        const auto attributes = node.attributes();
        for (int i = 0; i < attributes.size(); ++i) {
            const auto attr = attributes.item(i);
            if (attr.nodeName().section(':', -1) == name) return attr.nodeValue().trimmed();
        }
    }
    auto style = node.attribute("style").trimmed();
    if (style.startsWith('?')) style = resolveAlias(ResourceRef(style), type).original();
    return styleItem(style, key, type);
}

ResourceRef ResourceResolver::resolveAlias(const ResourceRef &ref, Icon::Type preferredType, bool *viaTheme) const
{
    if (viaTheme) *viaTheme = false;
    if (!ref.isValid() && !ref.isAttribute()) return {};
    ResourceRef current = ref;
    QSet<QString> seen;
    while (current.isAttribute() || current.isValid()) {
        if (seen.size() >= maxHops || seen.contains(current.original())) {
            record(ref, ResourceDiagnostics::Cycle, current.original());
            return {};
        }
        seen.insert(current.original());
        if (viaTheme && current.isAttribute()) *viaTheme = true;
        const QString target = current.isAttribute()
                ? styleItem(theme, attributeName(current.original()), preferredType)
                : bestAlias(current, preferredType);
        if (target.isEmpty()) {
            if (current.isAttribute()) {
                record(current, ResourceDiagnostics::Unresolved, theme);
                return {};
            }
            break;
        }
        if (current.isAttribute()) record(current, ResourceDiagnostics::Resolved, target);
        current = ResourceRef(target);
    }
    return current.original() == ref.original() ? ResourceRef() : current;
}

ResourceResolver::Value ResourceResolver::resolveColor(const ResourceRef &ref, Icon::Type type) const
{
    ResourceRef current = ref;
    QSet<QString> selectors;
    qreal opacity = 1;
    while (selectors.size() < maxHops) {
        const auto target = resolveAlias(current, type);
        if (!target.original().isEmpty()) current = target;
        Value result;
        if (current.isFramework() && current.type() == "color") {
            result.color = frameworkColor(current.name(), configuration.api);
            if (!result.color.isValid()) record(current, ResourceDiagnostics::Unresolved);
            else if (tracing) record(current, ResourceDiagnostics::Resolved, result.color.name(QColor::HexArgb));
        } else if (!current.isValid()) {
            if (current.isAttribute()) return {};
            if (current.original().startsWith('@')) {
                record(current, ResourceDiagnostics::Unresolved);
                return {};
            }
            result.color = literalColor(current.original());
        } else {
            result = colorValue(current, type);
            if (!result.found && (current.type() == "color" || current.type() == "drawable")) {
                const auto xml = resolveXml(current, type);
                if (!xml.found) return {};
                if (selectors.contains(xml.filePath)) {
                    record(current, ResourceDiagnostics::Cycle, sourcePath(xml.filePath));
                    return {};
                }
                selectors.insert(xml.filePath);
                const auto root = xmlRoot(xml.filePath);
                if (root.tagName() != "selector") return {};
                // A static preview uses the default state, or the first item if none is defined.
                auto item = root.firstChildElement("item");
                auto selected = item;
                for (; !item.isNull(); item = item.nextSiblingElement("item")) {
                    const auto attributes = item.attributes();
                    bool conditional = false;
                    for (int i = 0; i < attributes.size(); ++i)
                        if (attributes.item(i).nodeName().section(':', -1).startsWith("state_")) conditional = true;
                    if (!conditional) {
                        selected = item;
                        break;
                    }
                }
                bool ok = false;
                const qreal alpha = styledAttribute(selected, "alpha", type).toDouble(&ok);
                if (ok && qIsFinite(alpha)) opacity *= qBound<qreal>(0, alpha, 1);
                current = ResourceRef(styledAttribute(selected, "color", type));
                continue;
            }
        }
        if (!result.color.isValid()) return {};
        result.found = true;
        if (opacity != 1) result.color.setAlphaF(result.color.alphaF() * opacity);
        return result;
    }
    return {};
}
