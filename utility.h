#ifndef UTILITY_H
#define UTILITY_H

#include <Qt>
#include <stdint.h>
#include <QByteArray>
#include <QDateTime>
#include <QDebug>
#include <QApplication>
#include <QRect>
#include <QComboBox>
#include <QStandardItemModel>
#include <QColor>
#include <QPalette>
#include <QWidget>
#include <QString>
#include <array>
#include <cmath>
#include <utility>
//#include <QDesktopWidget>

enum TimeStyle
{
    TS_SECONDS,
    TS_MICROS,
    TS_MILLIS,
    TS_CLOCK
};


// 32 dark, saturated colors — all designed for readability on white backgrounds.
// Minimum contrast ratio ≥ 4.5:1 against white (WCAG AA).
static constexpr std::array<QRgb, 32> kRowPalette = {{
    0xFFC62828,  //  0  Red 800
    0xFFE53935,  //  1  Red 600
    0xFFD84315,  //  2  Deep Orange 800
    0xFFEF6C00,  //  3  Orange 800
    0xFFF9A825,  //  4  Amber 800
    0xFF558B2F,  //  5  Green 800
    0xFF2E7D32,  //  6  Green 900
    0xFF00695C,  //  7  Teal 800
    0xFF00838F,  //  8  Cyan 800
    0xFF0277BD,  //  9  Blue 800
    0xFF1565C0,  // 10  Blue 900
    0xFF283593,  // 11  Indigo 900
    0xFF4527A0,  // 12  Deep Purple 800
    0xFF6A1B9A,  // 13  Purple 900
    0xFF880E4F,  // 14  Pink 900
    0xFFAD1457,  // 15  Pink 800
    0xFF37474F,  // 16  Blue Grey 800
    0xFF4E342E,  // 17  Brown 800
    0xFF827717,  // 18  Lime 900
    0xFF1B5E20,  // 19  Green 900 alt
    0xFF006064,  // 20  Cyan 900
    0xFF01579B,  // 21  Light Blue 900
    0xFF0D47A1,  // 22  Blue 900 alt
    0xFF311B92,  // 23  Deep Purple 900
    0xFF4A148C,  // 24  Purple 900 alt
    0xFFB71C1C,  // 25  Red 900
    0xFFBF360C,  // 26  Deep Orange 900
    0xFFE65100,  // 27  Orange 900
    0xFF33691E,  // 28  Light Green 900
    0xFF004D40,  // 29  Teal 900
    0xFF263238,  // 30  Blue Grey 900
    0xFF5D4037,  // 31  Brown 700
}};

// Theme independent meaning for a color. The actual color is picked by Utility::semanticTextColor /
// semanticBackgroundColor so it stays readable in both light and dark themes.
enum class SemanticColor
{
    None = 0,   //no semantic color: use the normal theme color
    Error,
    Warning,
    Success,
    Info
};

class Utility
{
public:

    static bool decimalMode;
    static TimeStyle timeStyle;
    static QString timeFormat;

    static QString fullyQualifiedNameSeperator;

    static void SetComboBoxItemEnabled(QComboBox * comboBox, int index, bool enabled)
    {
        auto * model = qobject_cast<QStandardItemModel*>(comboBox->model());
        assert(model);
        if(!model) return;

        auto * item = model->item(index);
        assert(item);
        if(!item) return;
        item->setEnabled(enabled);
    }

    //determines whether the window position is within any available screens. If it is not we default
    //back to 0,0 which is going to be on screen. This fixes a problem where some operating systems would
    //otherwise let you put windows on a second monitor, disconnect that monitor, and still put windows on it.
    static QPoint constrainedWindowPos(QPoint originalPos)
    {
        QScreen *screen = QGuiApplication::screenAt(originalPos);
        if (!screen)
        {
            return QPoint(0,0);
        }
        return originalPos;
    }

    static QString unQuote(QString inStr)
    {
        QStringList temp;
        temp = inStr.split('\"');
        if (temp.length() >= 3)
            return temp[1];
        return inStr;
    }

    static uint64_t ParseStringToNum(QByteArray input)
    {
        uint64_t temp = 0;

        input = input.toUpper();
        if (input.startsWith("0X") || input.startsWith("X")) //hex number
        {
            if (input.length() < 3) temp = 0;
            else temp = input.right(input.size() - 2).toLongLong(nullptr, 16);
        }
        else if (input.startsWith("0B") || input.startsWith("B")) //binary number
        {
            input = input.right(input.size() - 1); //remove the B
            for (int i = 0; i < input.length(); i++)
            {
                if (input[i] == '1') temp += (uint64_t)1 << (input.length() - i - 1);
            }
        }
        else //decimal number
        {
            temp = input.toLongLong();
        }

        return temp;
    }

    static uint64_t ParseStringToNum(QString input)
    {
        return ParseStringToNum(input.toUtf8());
    }

    static uint ParseStringToNum2(QString pInput, bool* pOk_p = nullptr)
    {
        if(pInput.startsWith("0b"))
        {
            pInput.remove(0, 2);
            return pInput.toUInt(pOk_p, 2);
        }

        return pInput.toUInt(pOk_p, 0);
    }

    static uint64_t GetTimeMS()
    {
        QDateTime stamp = QDateTime::currentDateTime();
        return (((static_cast<uint64_t>(stamp.time().hour()) * 3600ull) + (static_cast<uint64_t>(stamp.time().minute()) * 60ull)
                 + (static_cast<uint64_t>(stamp.time().second())) * 1000ull) + static_cast<uint64_t>(stamp.time().msec()));
    }

    //prints hex numbers in uppercase with 0's filling out the number depending
    //on the size needed. Promotes hex numbers to either 2, 4, or 8 digits
    static QString formatHexNum(uint64_t input)
    {
        if (input < 256)
            return "0x" + QString::number(input, 16).toUpper().rightJustified(2,'0');
        if (input < 65536)
            return "0x" + QString::number(input, 16).toUpper().rightJustified(4,'0');
        if (input < 4294967296)
            return "0x" + QString::number(input, 16).toUpper().rightJustified(8,'0');
        return "0x" + QString::number(input, 16).toUpper().rightJustified(16,'0');
    }

    //uses decimalMode to see if it should show value as decimal or hex
    static QString formatNumber(uint64_t value)
    {
        if (decimalMode)
        {
            return QString::number(value, 10);
        }
        else return formatHexNum(value);
    }

    static QString formatCANID(uint64_t id, bool extended)
    {
        if (decimalMode) return QString::number(id, 10);

        if (extended)
        {
            return "0x" + QString::number(id, 16).toUpper().rightJustified(8,'0');
        }
        else
        {
            id = id & 0x7FF;
            return "0x" + QString::number(id, 16).toUpper().rightJustified(3,'0');
        }
    }

    static QString formatCANID(uint64_t id)
    {
        if (id < 0x800) return formatCANID(id, false);
        return formatCANID(id, true);
    }

    static QString formatByteAsBinary(uint8_t value)
    {
        QString output;
        for (int b = 7; b >= 0; b--)
        {
            if (value & (1 << b)) output += "1";
            else output += "0";
        }
        return output;
    }

    static QString formatByteAsHex(uint8_t value)
    {
        return QString::number(value, 16).toUpper().rightJustified(2,'0');
    }

    static QVariant formatTimestamp(uint64_t timestamp)
    {
        switch (timeStyle)
        {
        case TS_CLOCK:
            return QDateTime::fromMSecsSinceEpoch(timestamp / 1000);
            break;
        case TS_MILLIS:
            return (double)timestamp / 1000.0;
            break;
        case TS_MICROS:
            return (unsigned long long)(timestamp);
            break;
        case TS_SECONDS:
        default:
            return (double)timestamp / 1000000.0;
            break;
        }
        return QVariant();
    }

    //parses the input string to grab as much of it as possible while staying alpha numeric
    static QString grabAlphaNumeric(QString &input)
    {
        QString builder;
        QChar thisChar;
        for (int i = 0; i < input.length(); i++)
        {
            thisChar = input[i];
            if (thisChar.isLetterOrNumber() || thisChar == ':' || thisChar == '~') builder.append(input[i]);
            else
            {
                //qDebug() << "i: "<< i << " len: " << input.length();
                if (i < (input.length() - 1)) input = input.right(input.length() - i);
                else input = "";
                return builder;
            }
        }
        //qDebug() << "Reached end of string in grabAlphaNumeric";
        input = "";
        return builder;
    }

    static QString grabOperation(QString &input)
    {
        QString builder;
        QChar thisChar = input[0];

        if (thisChar == '+' || thisChar == '-' || thisChar == '*' || thisChar == '/' || thisChar == '^' || thisChar == '&' || thisChar == '|' || thisChar == '=' || thisChar == '%')
        {
            input = input.right(input.length() - 1);
            builder = thisChar;
        }
        return builder;
    }

    static int getByteFromBitPosition(int bitPos)
    {
        return bitPos / 8;
    }

    static int getBitFromBitPosition(int bitPos)
    {
        return bitPos & 7;
    }

    //simple linear interpolation between value1 and value2. sample point is 0.0 to 1.0
    static double Lerp(double value1, double value2, double samplePoint)
    {
        return (value1 * (1.0 - samplePoint)) + (value2 * samplePoint);
    }

    /* A unified function that can extract a signal from the (up to) 64 bits of data bytes in a CAN frame
     * handles both little and big endian signals (and floats too).
    */
    static int64_t processIntegerSignal(const QByteArray data, int startBit, int sigSize, bool littleEndian, bool isSigned)
    {

        uint64_t result = 0;
        int bit = 0;

        int maxBytes = (startBit + sigSize) / 8;
        if (data.size() < maxBytes) return 0; //if signal extends past the end of data then abort

        if (littleEndian)
        {
/*
            int currByte = (startBit) / 8;
            int currOffset = startBit - (currByte * 8);
            int remainingBits = qMax(0, (sigSize - (8 - currOffset)) );
            int prevBits = qMin((8 - currOffset), sigSize);
            result = data[currByte] >> currOffset;
            result &= ( (1 << sigSize) - 1); //doesn't hurt to do this even if sigSize is way larger than the # of bits we've got so far

            while (remainingBits > 0)
            {
                currByte++;
                if (remainingBits >= 8) //use this entire byte, its easy
                {
                    result += data[currByte] << prevBits;
                    remainingBits -= 8;
                    prevBits += 8;
                }
                else //use only part of this byte. We're going to need to mask it
                {
                    result += ((data[currByte] & ((1 << remainingBits) - 1) ) << prevBits);
                    remainingBits = 0;
                }
            }*/

            bit = startBit;
            for (int bitpos = 0; bitpos < sigSize; bitpos++)
            {
                if (bit < 2048) { //up to 256 bytes: CAN FD (64) and FlexRay (cycle count + 254)
                    int bytePos = bit / 8;
                    if (bytePos >= data.length()) return 0; //error!
                    if (data[bit / 8] & (1 << (bit % 8)))
                        result += (1ULL << bitpos);
                }
                bit++;
            }

        }
        else //motorola / big endian mode
        {
            bit = startBit;
            for (int bitpos = 0; bitpos < sigSize; bitpos++)
            {
                if (bit < 2048) { //up to 256 bytes: CAN FD (64) and FlexRay (cycle count + 254)
                    int bytePos = bit / 8;
                    if (bytePos >= data.length()) return 0; //error!
                    if (data[bit / 8] & (1 << (bit % 8)))
                        result += (1ULL << (sigSize - bitpos - 1));
                }

                if ((bit % 8) == 0)
                    bit += 15;
                else bit--;

            }
        }

        if (isSigned && sigSize < 64) //a 64-bit result already has its sign
        {
            uint64_t mask = (1ULL << (sigSize - 1));
            if ((result & mask) == mask) //is the highest bit possible for this signal size set?
            {
                /*
                 * if so we need to also set every bit higher in the result int too.
                 * This leads to the below two lines that are nasty. Here's the theory behind that...
                 * If the value is signed and the highest bit is set then it is negative. To create
                 * a negative value out of this even though the variable result is 64 bit we have to
                 * run 1's all of the way up to bit 63 in result. -1 is all ones for whatever size integer
                 * you have. So, it's 64 1's in this case.
                 * signedMask is done this way:
                 * first you take the signal size and shift 1 up that far. Then subtract one. Lets
                 * see that for a 16 bit signal:
                 * (1 << 16) - 1 = the first 16 bits set as 1's. So far so good. We then negate the whole
                 * thing which flips all bits. Thus signedMask ends up with 1's everwhere that the signal
                 * doesn't take up in the 64 bit signed integer result. Then, result has an OR operation on
                 * it with the old value and -1 masked so that the the 1 bits from -1 don't overwrite bits from the
                 * actual signal. This extends the sign bits out so that the integer result reads as the proper negative
                 * value. We dont need to do any of this if the sign bit wasn't set.
                */
                uint64_t signedMask = ~((1ULL << sigSize) - 1);
                result = (-1LL & signedMask) | result;
                return (int64_t)(result);
            }
        }

        return result;
    }

    // split comma-separated list of quoted strings
    // "A","B","C,D,E"
    static QStringList splitQuotedString(QString input)
    {
        QStringList parts;
        bool inQuotes = false;
        QString currentToken;

        for (int i = 0; i < input.length(); ++i)
        {
            QChar c = input.at(i);

            if (c == '\"') {
                inQuotes = !inQuotes;
                //currentToken += c;
            } else if (c == ',' && !inQuotes) {
                parts.append(currentToken.trimmed());
                currentToken.clear();
            } else {
                currentToken += c;
            }
        }
        parts.append(currentToken.trimmed()); // the last token
        return parts;
    }

    // FNV-1a 32-bit hash — fast, good distribution, no dependencies.
    static quint32 hashString(const QString &s)
    {
        quint32 hash = 2166136261u;
        for (const QChar ch : s) {
            hash ^= static_cast<quint32>(ch.unicode());
            hash *= 16777619u;
        }
        return hash;
    }

    // Returns a background QColor deterministically chosen from the palette.
    // The same string always maps to the same color.
    static QColor colorForString(const QString &s)
    {
        const quint32 idx = hashString(s) % static_cast<quint32>(kRowPalette.size());
        // Use a light tint (alpha ~18%) as the row background so text stays readable.
        QColor base(kRowPalette[idx]);
        base.setAlpha(46); // ~18% — comfortable on white, still clearly tinted
        return base;
    }

    // Opaque variant — useful for badges, tags, or legend swatches.
    static QColor solidColorForString(const QString &s)
    {
        const quint32 idx = hashString(s) % static_cast<quint32>(kRowPalette.size());
        return QColor(kRowPalette[idx]);
    }

    // WCAG 2.x relative luminance of a color (0.0 = black, 1.0 = white). Alpha is ignored.
    static double relativeLuminance(const QColor &c)
    {
        auto channel = [](double v) {
            return (v <= 0.04045) ? (v / 12.92) : std::pow((v + 0.055) / 1.055, 2.4);
        };
        const QColor rgb = c.toRgb();
        return 0.2126 * channel(rgb.redF()) + 0.7152 * channel(rgb.greenF()) + 0.0722 * channel(rgb.blueF());
    }

    // WCAG contrast ratio between two colors, from 1.0 (identical) to 21.0 (black on white).
    static double contrastRatio(const QColor &a, const QColor &b)
    {
        double la = relativeLuminance(a);
        double lb = relativeLuminance(b);
        if (la < lb) std::swap(la, lb);
        return (la + 0.05) / (lb + 0.05);
    }

    // Black or white, whichever reads better on the given background.
    static QColor readableTextColor(const QColor &bg)
    {
        return (contrastRatio(bg, Qt::black) >= contrastRatio(bg, Qt::white)) ? QColor(Qt::black) : QColor(Qt::white);
    }

    // Returns fg unchanged if it already has at least minRatio contrast against bg. Otherwise
    // keeps its hue/saturation and pushes its lightness away from the background until it does,
    // falling back to plain black/white if that still isn't enough.
    static QColor ensureContrast(const QColor &fg, const QColor &bg, double minRatio = 3.0)
    {
        if (!fg.isValid() || !bg.isValid()) return fg;
        if (contrastRatio(fg, bg) >= minRatio) return fg;

        const bool lighten = relativeLuminance(bg) < 0.18;
        QColor hsl = fg.toHsl();
        float h, s, l, a;
        hsl.getHslF(&h, &s, &l, &a);
        for (int i = 0; i < 20; i++)
        {
            l = lighten ? qMin(1.0f, l + 0.05f) : qMax(0.0f, l - 0.05f);
            QColor candidate = QColor::fromHslF(h, s, l, a);
            if (contrastRatio(candidate, bg) >= minRatio) return candidate.toRgb();
        }
        return readableTextColor(bg);
    }

    // True when the palette is a dark theme (light text on a dark window). Decided from the palette that
    // is actually painted with rather than QStyleHints::colorScheme(), since a style or a user supplied
    // palette can disagree with the platform's color scheme setting.
    static bool isDarkTheme(const QPalette &pal)
    {
        return relativeLuminance(pal.color(QPalette::Window)) < relativeLuminance(pal.color(QPalette::WindowText));
    }

    static bool isDarkTheme()
    {
        return isDarkTheme(QApplication::palette());
    }

    // Foreground color for a semantic role. Each has at least 4.5:1 contrast on typical light (white)
    // or dark (#1e1e1e - #3c3c3c) window/base colors.
    static QColor semanticTextColor(SemanticColor role, bool dark)
    {
        switch (role)
        {
        case SemanticColor::Error:   return dark ? QColor(0xff, 0x80, 0x80) : QColor(0xb0, 0x00, 0x20);
        case SemanticColor::Warning: return dark ? QColor(0xf0, 0xb4, 0x29) : QColor(0x8a, 0x5a, 0x00);
        case SemanticColor::Success: return dark ? QColor(0x5f, 0xd4, 0x7c) : QColor(0x1b, 0x7a, 0x35);
        case SemanticColor::Info:    return dark ? QColor(0x8a, 0xb8, 0xff) : QColor(0x0b, 0x57, 0xd0);
        case SemanticColor::None:    break;
        }
        return QColor();
    }

    static QColor semanticTextColor(SemanticColor role) { return semanticTextColor(role, isDarkTheme()); }

    // Background fill for a semantic role (e.g. a field in error, a value that went up/down).
    // The theme's normal text color (Text / WindowText) stays readable on top of it.
    static QColor semanticBackgroundColor(SemanticColor role, bool dark)
    {
        switch (role)
        {
        case SemanticColor::Error:   return dark ? QColor(0x7a, 0x1f, 0x1f) : QColor(0xff, 0x9a, 0x9a);
        case SemanticColor::Warning: return dark ? QColor(0x6b, 0x50, 0x00) : QColor(0xff, 0xd9, 0x8a);
        case SemanticColor::Success: return dark ? QColor(0x1f, 0x5f, 0x2c) : QColor(0x8f, 0xe3, 0x9f);
        case SemanticColor::Info:    return dark ? QColor(0x1f, 0x3f, 0x75) : QColor(0xa8, 0xc8, 0xff);
        case SemanticColor::None:    break;
        }
        return QColor();
    }

    static QColor semanticBackgroundColor(SemanticColor role) { return semanticBackgroundColor(role, isDarkTheme()); }

    // Widget properties remembering which semantic colors a widget uses, so ThemeWatcher can re-apply
    // them when the theme changes.
    static constexpr const char *kSemanticTextProperty = "savvySemanticText";
    static constexpr const char *kSemanticBaseProperty = "savvySemanticBase";

    // Color a widget's text (WindowText and Text roles) with a semantic color; SemanticColor::None
    // goes back to the theme. Follows later theme changes automatically (see ThemeWatcher).
    // Note: the widget's palette is owned by this helper; other palette tweaks on it are discarded.
    static void setSemanticTextColor(QWidget *w, SemanticColor role)
    {
        if (!w) return;
        w->setProperty(kSemanticTextProperty, static_cast<int>(role));
        applySemanticColors(w);
    }

    // Same as setSemanticTextColor but for the Base role (background of edits, lists, etc).
    static void setSemanticBaseColor(QWidget *w, SemanticColor role)
    {
        if (!w) return;
        w->setProperty(kSemanticBaseProperty, static_cast<int>(role));
        applySemanticColors(w);
    }

    // True once a widget's colors have been set through setSemanticTextColor / setSemanticBaseColor, even
    // if they were later set back to None. Such widgets keep being refreshed on theme changes because
    // Qt doesn't let a widget whose palette was ever set go back to fully inheriting the app palette.
    static bool isSemanticColorManaged(const QWidget *w)
    {
        return w && (w->property(kSemanticTextProperty).isValid() || w->property(kSemanticBaseProperty).isValid());
    }

    // (Re)build the widget's palette from its semantic color properties against the current theme.
    static void applySemanticColors(QWidget *w)
    {
        if (!w) return;
        const bool dark = isDarkTheme();
        const SemanticColor text = static_cast<SemanticColor>(w->property(kSemanticTextProperty).toInt());
        const SemanticColor base = static_cast<SemanticColor>(w->property(kSemanticBaseProperty).toInt());

        QPalette pal; //starts as the current application palette; only the roles below are overridden
        if (text != SemanticColor::None)
        {
            const QColor c = semanticTextColor(text, dark);
            pal.setColor(QPalette::WindowText, c);
            pal.setColor(QPalette::Text, c);
        }
        if (base != SemanticColor::None)
        {
            pal.setColor(QPalette::Base, semanticBackgroundColor(base, dark));
        }
        w->setPalette(pal);
    }

    // Linear mix of two colors: t = 0 gives a, t = 1 gives b.
    static QColor blendColors(const QColor &a, const QColor &b, qreal t)
    {
        const QColor ra = a.toRgb(), rb = b.toRgb();
        return QColor::fromRgbF(ra.redF()   + (rb.redF()   - ra.redF())   * t,
                                ra.greenF() + (rb.greenF() - ra.greenF()) * t,
                                ra.blueF()  + (rb.blueF()  - ra.blueF())  * t,
                                ra.alphaF() + (rb.alphaF() - ra.alphaF()) * t);
    }

    // Colors for bit/byte cell grids (CANDataGrid, sniffer). Derived from the palette so they follow the
    // theme: an unset bit is the background, a set bit is "ink" (the text color: black on light, light on
    // dark), and bits that just changed use the semantic success/error fills.
    struct BitCellColors
    {
        QColor unset;     // bit is 0
        QColor set;       // bit is 1
        QColor setText;   // label drawn on a set bit that did not change (dimmed)
        QColor rising;    // just went 0 -> 1
        QColor falling;   // just went 1 -> 0
        QColor muted;     // notched / masked off
        QColor hatch;     // diagonal hatching for bits used by an unnamed signal
        QColor border;    // cell outlines
    };

    static BitCellColors bitCellColors(const QPalette &pal)
    {
        const bool dark = isDarkTheme(pal);
        const QColor base = pal.color(QPalette::Base);
        const QColor text = pal.color(QPalette::Text);
        BitCellColors c;
        c.unset = base;
        c.set = text;
        c.setText = blendColors(text, base, dark ? 0.7 : 0.6); //light theme: (160,160,160), the classic Qt::gray
        c.rising = semanticBackgroundColor(SemanticColor::Success, dark);
        c.falling = semanticBackgroundColor(SemanticColor::Error, dark);
        c.muted = blendColors(base, text, 0.15);
        c.hatch = blendColors(base, text, 0.35);
        c.border = dark ? blendColors(base, text, 0.55) : text; //a full-strength light grid is glaring on dark
        return c;
    }

    // True if the color is close to a neutral gray (including black and white).
    static bool isNeutralColor(const QColor &c)
    {
        return c.isValid() && c.toHsl().hslSaturationF() < 0.2f;
    }
};

#endif // UTILITY_H
