#include "core/Project.h"
#include <QFileInfo>
#include <QJsonArray>
#include <algorithm>
#include <tuple>

QJsonObject TitleStyle::toJson() const {
    return {{"text",text},{"family",family},{"size",size},{"x",x},{"y",y},
        {"color",color.name(QColor::HexArgb)},{"outlineColor",outlineColor.name(QColor::HexArgb)},
        {"outline",outline},{"bold",bold},{"italic",italic},{"shadow",shadow}};
}

TitleStyle TitleStyle::fromJson(const QJsonObject& json) {
    TitleStyle style;
    style.text=json["text"].toString(style.text).left(2000);
    style.family=json["family"].toString(style.family);
    style.size=std::clamp(json["size"].toDouble(style.size),1.,40.);
    style.x=std::clamp(json["x"].toDouble(style.x),0.,100.);
    style.y=std::clamp(json["y"].toDouble(style.y),0.,100.);
    const QColor fill(json["color"].toString()), stroke(json["outlineColor"].toString());
    if(fill.isValid()) style.color=fill;
    if(stroke.isValid()) style.outlineColor=stroke;
    style.outline=std::clamp(json["outline"].toDouble(style.outline),0.,25.);
    style.bold=json["bold"].toBool(style.bold);
    style.italic=json["italic"].toBool(style.italic);
    style.shadow=json["shadow"].toBool(style.shadow);
    return style;
}

bool TitleStyle::operator==(const TitleStyle& other) const {
    return std::tie(text,family,size,x,y,color,outlineColor,outline,bold,italic,shadow)==
        std::tie(other.text,other.family,other.size,other.x,other.y,other.color,
                 other.outlineColor,other.outline,other.bold,other.italic,other.shadow);
}

Framing Event::framingAt(Time source) const {
    if(pan.empty()) return {};
    auto b=pan.lower_bound(source);
    if(b==pan.end()) return pan.rbegin()->second;
    if(b==pan.begin() || b->first==source) return b->second;
    auto a=std::prev(b);
    double f=double(source-a->first)/(b->first-a->first);
    Framing result;
    for(int i=0;i<Framing::Count;++i)
        result.values[i]=a->second.values[i]*(1-f)+b->second.values[i]*f;
    return result;
}

QString MediaInfo::fileName() const { return QFileInfo(path).fileName(); }

const MediaInfo* ProjectData::findMedia(int id) const {
    const auto it = std::lower_bound(media.begin(), media.end(), id,
        [](const MediaInfo& medium, int key) { return medium.id < key; });
    return it != media.end() && it->id == id ? &*it : nullptr;
}

Track* ProjectData::findTrack(int id) {
    for (auto& t : tracks)
        if (t.id == id) return &t;
    return nullptr;
}

void ProjectData::assignTrackColors() {
    if (std::all_of(tracks.begin(), tracks.end(), [](const Track& track) { return track.color.isValid(); }))
        return;
    static constexpr std::array<QRgb, 10> palette{
        0xff4f86cf, 0xff4ca77a, 0xff9879cc, 0xffdc8851, 0xff54abae,
        0xffc86686, 0xffc2a14c, 0xff829c4e, 0xffd06761, 0xff718ab0
    };
    std::array<int, palette.size()> uses{};
    for (const auto& track : tracks) {
        if (!track.color.isValid()) continue;
        const auto color = std::find(palette.begin(), palette.end(), track.color.rgb());
        if (color != palette.end()) ++uses[color - palette.begin()];
    }
    for (auto& track : tracks) {
        if (track.color.isValid()) continue;
        const auto slot = std::min_element(uses.begin(), uses.end()) - uses.begin();
        track.color = QColor::fromRgb(palette[slot]);
        ++uses[slot];
    }
}

Time ProjectData::duration() const {
    Time d = 0;
    for (const auto& t : tracks)
        for (const auto& e : t.events) d = std::max(d, e.end());
    return d;
}

static QJsonValue t2j(Time t) { return QJsonValue(double(t)); }
static Time j2t(const QJsonValue& v) { return Time(v.toDouble()); }

QJsonObject ProjectData::toJson() const {
    QJsonObject o;
    o["format"] = "nevada-project";
    o["version"] = 1;
    o["fillFrame"] = fillFrame;
    o["width"] = width;
    o["height"] = height;
    o["fpsNum"] = fps.num;
    o["fpsDen"] = fps.den;
    o["sampleRate"] = sampleRate;
    o["smoothGaps"] = smoothGaps;
    o["autoCrossfade"] = autoCrossfade;
    o["nextId"] = nextId;
    QJsonArray ma;
    for (const auto& m : media) {
        QJsonObject j;
        j["id"] = m.id;
        j["path"] = m.path;
        ma.append(j);
    }
    o["media"] = ma;
    QJsonArray ta;
    for (const auto& t : tracks) {
        QJsonObject j;
        j["id"] = t.id;
        j["type"] = t.type == TrackType::Video ? "video" : "audio";
        j["name"] = t.name;
        if (t.color.isValid()) j["color"] = t.color.name();
        j["mute"] = t.mute;
        j["solo"] = t.solo;
        j["level"] = t.level;
        j["height"] = t.height;
        QJsonArray ea;
        for (const auto& e : t.events) {
            QJsonObject k;
            k["id"] = e.id;
            k["media"] = e.mediaId;
            k["start"] = t2j(e.start);
            k["length"] = t2j(e.length);
            k["offset"] = t2j(e.offset);
            k["fadeIn"] = t2j(e.fadeIn);
            k["fadeOut"] = t2j(e.fadeOut);
            k["gain"] = e.gain;
            if(e.title) k["title"] = e.title->toJson();
            if (!e.color.isNeutral()) {
                k["color"] = QJsonObject{{"exposure", e.color.exposure}, {"contrast", e.color.contrast},
                                        {"saturation", e.color.saturation}, {"temperature", e.color.temperature}};
            }
            if(!e.pan.empty()){
                QJsonArray keys;
                for(const auto& key:e.pan){
                    QJsonArray row{t2j(key.first)};
                    for(int i=0;i<Framing::Rotation;++i) row.append(key.second.values[i]);
                    if (key.second.values[Framing::Rotation]!=0) row.append(key.second.values[Framing::Rotation]);
                    keys.append(row);
                }
                k["panCrop"]=keys;
            }
            k["group"] = e.groupId;
            ea.append(k);
        }
        j["events"] = ea;
        ta.append(j);
    }
    o["tracks"] = ta;
    QJsonArray mk;
    for (const auto& m : markers) {
        QJsonObject j;
        j["time"] = t2j(m.time);
        j["name"] = m.name;
        mk.append(j);
    }
    o["markers"] = mk;
    return o;
}

ProjectData ProjectData::fromJson(const QJsonObject& o) {
    ProjectData p;
    p.fillFrame = o["fillFrame"].toBool(false);
    p.width = o["width"].toInt(1920);
    p.height = o["height"].toInt(1080);
    p.fps = {o["fpsNum"].toInt(60), o["fpsDen"].toInt(1)};
    p.sampleRate = o["sampleRate"].toInt(48000);
    // Projects saved before 0.3 used hard cuts on overlap.
    p.smoothGaps = o["smoothGaps"].toBool(p.smoothGaps);
    p.autoCrossfade = o["autoCrossfade"].toBool(false);
    p.nextId = o["nextId"].toInt(1);
    for (const auto& v : o["media"].toArray()) {
        MediaInfo m;
        m.id = v.toObject()["id"].toInt();
        m.path = v.toObject()["path"].toString();
        p.media.push_back(m);  // metadata is re-probed by the caller
    }
    std::stable_sort(p.media.begin(), p.media.end(),
        [](const MediaInfo& left, const MediaInfo& right) { return left.id < right.id; });
    for (const auto& v : o["tracks"].toArray()) {
        QJsonObject j = v.toObject();
        Track t;
        t.id = j["id"].toInt();
        t.type = j["type"].toString() == "audio" ? TrackType::Audio : TrackType::Video;
        t.name = j["name"].toString();
        t.color = QColor(j["color"].toString());
        if (t.color.isValid()) t.color.setAlpha(255);
        t.mute = j["mute"].toBool();
        t.solo = j["solo"].toBool();
        t.level = j["level"].toDouble(1.0);
        t.height = j["height"].toInt(72);
        for (const auto& ev : j["events"].toArray()) {
            QJsonObject k = ev.toObject();
            Event e;
            e.id = k["id"].toInt();
            e.mediaId = k["media"].toInt();
            e.start = j2t(k["start"]);
            e.length = j2t(k["length"]);
            e.offset = j2t(k["offset"]);
            e.fadeIn = j2t(k["fadeIn"]);
            e.fadeOut = j2t(k["fadeOut"]);
            e.gain = k["gain"].toDouble(1.0);
            if(k["title"].isObject()) e.title=TitleStyle::fromJson(k["title"].toObject());
            const auto color = k["color"].toObject();
            e.color = {std::clamp(color["exposure"].toInt(), -200, 200),
                       std::clamp(color["contrast"].toInt(), -100, 100),
                       std::clamp(color["saturation"].toInt(), -100, 100),
                       std::clamp(color["temperature"].toInt(), -100, 100)};
            for(const auto& key:k["panCrop"].toArray()){
                auto row=key.toArray();
                if((row.size()!=Framing::Count && row.size()!=Framing::Count+1) || !row.at(0).isDouble()) continue;
                Framing f;
                for(int i=0;i<row.size()-1;++i)
                    f.values[i]=std::clamp(row.at(i+1).toDouble(f.values[i]),Framing::minimum(i),Framing::maximum(i));
                double time=row.at(0).toDouble();
                if(time>=0 && time<9e18) e.pan[Time(time)]=f;
            }
            e.groupId = k["group"].toInt();
            t.events.push_back(e);
        }
        std::stable_sort(t.events.begin(), t.events.end(),
            [](const Event& left, const Event& right) { return left.start < right.start; });
        p.tracks.push_back(std::move(t));
    }
    for (const auto& v : o["markers"].toArray()) {
        Marker m;
        m.time = j2t(v.toObject()["time"]);
        m.name = v.toObject()["name"].toString();
        p.markers.push_back(m);
    }
    p.assignTrackColors();
    return p;
}
