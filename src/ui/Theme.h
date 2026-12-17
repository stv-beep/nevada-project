#pragma once
#include <QColor>
class QApplication;

namespace Theme {
void apply(QApplication& app);

// Timeline palette (VEGAS Pro 19 dark-like)
inline QColor bg()            { return QColor(0x26, 0x26, 0x26); }
inline QColor panel()         { return QColor(0x31, 0x31, 0x31); }
inline QColor trackVideo()    { return QColor(0x2e, 0x2e, 0x33); }
inline QColor trackAudio()    { return QColor(0x2c, 0x31, 0x2e); }
inline QColor trackHeader()   { return QColor(0x3a, 0x3a, 0x3a); }
inline QColor trackHeaderSel(){ return QColor(0x4a, 0x55, 0x66); }
inline QColor ruler()         { return QColor(0x1d, 0x1d, 0x1d); }
inline QColor text()          { return QColor(0xdd, 0xdd, 0xdd); }
inline QColor textDim()       { return QColor(0x99, 0x99, 0x99); }
inline QColor cursor()        { return QColor(0xff, 0xff, 0xff); }
inline QColor loopRegion()    { return QColor(0x3d, 0x6f, 0xb8); }
inline QColor marker()        { return QColor(0xf0, 0xa0, 0x30); }
inline QColor videoEvent()    { return QColor(0x3f, 0x5f, 0x8f); }
inline QColor audioEvent()    { return QColor(0x3f, 0x7f, 0x5f); }
inline QColor eventSelected() { return QColor(0xe8, 0xb0, 0x40); }
inline QColor accent()        { return QColor(0x4d, 0x8f, 0xe8); }
}
