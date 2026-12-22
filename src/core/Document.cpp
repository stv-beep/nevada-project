#include "core/Document.h"
#include "ui/Language.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

Document::Document(QObject* parent) : QObject(parent) { resetNew(); }

void Document::resetNew() {
    data = ProjectData();
    Track v;
    v.id = data.newId();
    v.type = TrackType::Video;
    v.name = "Video 1";
    Track a;
    a.id = data.newId();
    a.type = TrackType::Audio;
    a.name = "Audio 1";
    data.tracks = {v, a};
    data.assignTrackColors();
    undo.clear();
    filePath.clear();
    modified = false;
    cursor = 0;
    loopStart = loopEnd = 0;
    selectedTrackId = v.id;
    m_clipboard.clear();
    m_copiedColor.reset();
}

void Document::checkpoint(const QString& label) {
    undo.push(data, label);
    modified = true;
}

void Document::commit() {
    data.assignTrackColors();
    if(!data.findTrack(selectedTrackId)) selectedTrackId=data.tracks.empty()?0:data.tracks.front().id;
    sortEvents();
    emit changed();
    emit stateChanged();
}

void Document::setCursor(Time t) {
    t = std::max<Time>(0, t);
    if (t == cursor) return;
    cursor = t;
    emit cursorChanged(t);
}

void Document::setLoop(Time a, Time b) {
    if (a > b) std::swap(a, b);
    loopStart = std::max<Time>(0, a);
    loopEnd = std::max<Time>(0, b);
    emit loopChanged();
}

void Document::sortEvents() {
    for (auto& t : data.tracks)
        std::stable_sort(t.events.begin(), t.events.end(),
                         [](const Event& a, const Event& b) { return a.start < b.start; });
}

Event* Document::findEvent(int eventId, Track** track) {
    for (auto& t : data.tracks)
        for (auto& e : t.events)
            if (e.id == eventId) {
                if (track) *track = &t;
                return &e;
            }
    return nullptr;
}

int Document::selectedCount() const {
    int n = 0;
    for (const auto& t : data.tracks)
        for (const auto& e : t.events) n += e.selected ? 1 : 0;
    return n;
}

void Document::selectWithGroup(int eventId, bool additive) {
    Event* ev = findEvent(eventId);
    if (!ev) return;
    if (!additive) deselectAll();
    bool sel = additive ? !ev->selected : true;
    data.activeEventId = sel ? eventId : 0;
    int g = ev->groupId;
    for (auto& t : data.tracks)
        for (auto& e : t.events)
            if (e.id == eventId || (!ignoreGrouping && g != 0 && e.groupId == g)) e.selected = sel;
    emit changed();
}

void Document::addTrack(TrackType type) {
    checkpoint(type == TrackType::Video ? "Insert Video Track" : "Insert Audio Track");
    selectedTrackId = createTrack(type);
    commit();
}

int Document::createTrack(TrackType type) {
    Track t;
    t.id = data.newId();
    t.type = type;
    int n=1;
    do {
        t.name=QString(type==TrackType::Video ? "Video %1" : "Audio %1").arg(n++);
    } while (std::any_of(data.tracks.begin(),data.tracks.end(),[&](const Track& x){return x.name==t.name;}));
    if (type == TrackType::Video) {
        // VEGAS inserts new video tracks at the top
        data.tracks.insert(data.tracks.begin(), t);
    } else {
        data.tracks.push_back(t);
    }
    return t.id;
}

void Document::moveTrack(int id,int destination) {
    auto& tracks=data.tracks;
    auto it=std::find_if(tracks.begin(),tracks.end(),[id](const Track& t){return t.id==id;});
    if(it==tracks.end()) return;
    destination=std::clamp(destination,0,int(tracks.size())-1);
    if(it==tracks.begin()+destination) return;
    checkpoint(Ui::text("Mover pista"));
    Track track=std::move(*it);
    tracks.erase(it);
    tracks.insert(tracks.begin()+destination,std::move(track));
    selectedTrackId=id;
    commit();
}

void Document::deleteSelectedTrack() {
    auto it = std::find_if(data.tracks.begin(), data.tracks.end(),
                           [&](const Track& t) { return t.id == selectedTrackId; });
    if (it == data.tracks.end()) return;
    checkpoint("Delete Track");
    data.tracks.erase(it);
    selectedTrackId = data.tracks.empty() ? 0 : data.tracks.front().id;
    commit();
}

int Document::addMediaToTimeline(int mediaId, Time at, int preferredTrackId, bool newTracks) {
    const MediaInfo* m = data.findMedia(mediaId);
    if (!m) return 0;
    checkpoint("Add Media");
    deselectAll();
    const int group = insertMedia(*m, at, preferredTrackId, newTracks, true);
    commit();
    return group;
}

void Document::addMediaToTimeline(const QList<int>& mediaIds, Time at, int track, bool newTracks) {
    std::vector<const MediaInfo*> media;
    media.reserve(mediaIds.size());
    for (const int id : mediaIds)
        if (const auto* item = data.findMedia(id)) media.push_back(item);
    if (media.empty()) return;
    checkpoint("Add Media");
    deselectAll();
    for (size_t i = 0; i < media.size(); ++i) {
        insertMedia(*media[i], at, track, newTracks, i + 1 == media.size());
        at = mediaEnd(*media[i], at);
    }
    commit();
}

void Document::importMedia(std::vector<MediaInfo> media, Time at, int track, ImportTarget target) {
    if (media.empty()) return;
    const bool sequence = target == ImportTarget::Timelapse;
    const bool insert = at >= 0;
    checkpoint(sequence ? Ui::text("Importar secuencia de fotos") : Ui::text("Importar"));
    if (insert) deselectAll();
    if (sequence) {
        track = createTrack(TrackType::Video);
        selectedTrackId = track;
    }
    if (media.size() > 1) data.media.reserve(data.media.size() + media.size());
    for (auto& item : media) {
        item.id = data.newId();
        if (insert) {
            insertMedia(item, at, track, target == ImportTarget::NewTracks, &item == &media.back());
            at = mediaEnd(item, at);
        }
        data.media.push_back(std::move(item));
    }
    commit();
}

Time Document::mediaEnd(const MediaInfo& media, Time at) const {
    const Time start = snap(at);
    if (media.isImage) {
        const auto frames = stillFrames > 0 ? stillFrames : std::max<int64_t>(1, timeToFrame(snap(5 * kSecond), data.fps));
        return frameToTime(timeToFrame(start, data.fps) + frames, data.fps);
    }
    return start + std::max(frameTime(), snap(media.duration));
}

int Document::insertMedia(const MediaInfo& media, Time at, int preferredTrackId, bool newTracks, bool select) {
    auto findTrack = [&](TrackType type) -> Track* {
        if (!newTracks) {
            Track* pref = data.findTrack(preferredTrackId);
            if (pref && pref->type == type) return pref;
            for (auto& t : data.tracks)
                if (t.type == type) return &t;
        }
        return data.findTrack(createTrack(type));
    };
    at = snap(at);
    const Time len = mediaEnd(media, at) - at;
    int group = (media.hasVideo && media.hasAudio) ? data.newId() : 0;
    if (media.hasVideo) {
        Track* vt = findTrack(TrackType::Video);
        Event e;
        e.id = data.newId();
        e.mediaId = media.id;
        e.start = at;
        e.length = len;
        e.groupId = group;
        e.selected = select;
        if (select) data.activeEventId = e.id;
        if (newTracks) selectedTrackId = vt->id;
        vt->events.push_back(e);
    }
    if (media.hasAudio && !media.isImage) {
        Track* atr = findTrack(TrackType::Audio);
        Event e;
        e.id = data.newId();
        e.mediaId = media.id;
        e.start = at;
        e.length = len;
        e.groupId = group;
        e.selected = select;
        if (select && (!media.hasVideo || preferredTrackId == atr->id)) data.activeEventId = e.id;
        if (newTracks && !media.hasVideo) selectedTrackId = atr->id;
        atr->events.push_back(e);
    }
    return group;
}

int Document::addTitle(Time at, int preferredTrackId, const TitleStyle& style) {
    Event event;
    event.start=std::max<Time>(0,snap(at));
    event.length=std::max(frameTime(),snap(5*kSecond));
    event.title=style;
    auto track=std::find_if(data.tracks.begin(),data.tracks.end(),[&](const Track& t){
        return t.type==TrackType::Video && t.id==preferredTrackId;
    });
    checkpoint(Ui::text("Añadir texto"));
    deselectAll();
    if(track==data.tracks.end() || std::any_of(track->events.begin(),track->events.end(),[&](const Event& e){
        return e.start<event.end() && event.start<e.end();
    })){
        Track titleTrack;
        titleTrack.id=data.newId();
        titleTrack.name=Ui::text("Textos");
        track=data.tracks.insert(track==data.tracks.end()?data.tracks.begin():track,std::move(titleTrack));
    }
    event.id=data.newId();
    event.selected=true;
    data.activeEventId=event.id;
    selectedTrackId=track->id;
    track->events.push_back(event);
    commit();
    setCursor(event.start);
    return event.id;
}

void Document::setTitle(int eventId, const TitleStyle& style) {
    auto event=findEvent(eventId);
    if(!event || !event->title || *event->title==style) return;
    checkpoint(Ui::text("Editar texto"));
    event->title=style;
    commit();
}

void Document::splitAtCursor() {
    Time c = snap(cursor);
    bool anySel = false;
    for (const auto& t : data.tracks)
        for (const auto& e : t.events)
            if (e.selected && c > e.start && c < e.end()) anySel = true;
    bool any = false;
    for (const auto& t : data.tracks)
        for (const auto& e : t.events)
            if (c > e.start && c < e.end() && (!anySel || e.selected)) any = true;
    if (!any) return;
    checkpoint("Split");
    std::map<int, int> newGroups;
    for (auto& t : data.tracks) {
        std::vector<Event> added;
        for (auto& e : t.events) {
            if (!(c > e.start && c < e.end()) || (anySel && !e.selected)) continue;
            Event right = e;
            right.id = data.newId();
            if (data.activeEventId == e.id) data.activeEventId = right.id;
            Time cut = c - e.start;
            right.start = c;
            right.offset = e.offset + cut;
            right.length = e.length - cut;
            right.fadeIn = 0;
            e.length = cut;
            e.fadeOut = 0;
            if (e.groupId) {
                auto it = newGroups.find(e.groupId);
                if (it == newGroups.end()) it = newGroups.emplace(e.groupId, data.newId()).first;
                right.groupId = it->second;
            }
            e.selected = false;
            right.selected = true;
            added.push_back(right);
        }
        for (auto& a : added) t.events.push_back(a);
    }
    commit();
}

std::optional<Document::MulticamSelection> Document::multicamSelection() const {
    MulticamSelection result;
    result.end = data.duration();
    const bool solo = std::any_of(data.tracks.begin(), data.tracks.end(),
        [](const Track& track) { return track.type == TrackType::Video && track.solo; });
    for (const auto& track : data.tracks) {
        if (track.type != TrackType::Video) continue;
        const Event* selected = nullptr;
        for (const auto& event : track.events) {
            if (!event.selected) continue;
            const auto* media = data.findMedia(event.mediaId);
            if (selected || event.title || !media || !media->hasVideo || media->isImage ||
                track.mute || (solo && !track.solo)) return std::nullopt;
            selected = &event;
        }
        if (!selected) continue;
        result.events.push_back(selected->id);
        result.start = std::max(result.start, selected->start);
        result.end = std::min(result.end, selected->end());
    }
    if (result.events.size() < 2 || result.events.size() > 3) return std::nullopt;
    auto first = timeToFrame(result.start, data.fps);
    if (frameToTime(first, data.fps) < result.start) ++first;
    result.start = frameToTime(first, data.fps);
    if (result.start >= result.end) return std::nullopt;
    for (const auto& track : data.tracks) {
        if (track.type != TrackType::Video) continue;
        const bool camera = std::any_of(track.events.begin(), track.events.end(),
            [](const Event& event) { return event.selected; });
        if (camera && std::any_of(track.events.begin(), track.events.end(), [&](const Event& event) {
                return !event.selected && !event.title && event.start < result.end && result.start < event.end();
            })) return std::nullopt;
    }
    return result;
}

bool Document::applyMulticamCuts(const MulticamCuts& cuts) {
    const auto selection = multicamSelection();
    if (!selection || cuts.empty() || cuts.begin()->first != selection->start) return false;
    for (const auto& [at, camera] : cuts)
        if (at >= selection->end || snap(at) != at ||
            camera < 0 || size_t(camera) >= selection->events.size()) return false;

    checkpoint(Ui::text("Cortes multicámara"));
    for (const int id : selection->events) {
        Track* track = nullptr;
        const Event source = *findEvent(id, &track);
        std::vector<std::pair<Time, Time>> ranges;
        const auto append = [&](Time start, Time end) {
            if (start >= end) return;
            if (!ranges.empty() && ranges.back().second == start) ranges.back().second = end;
            else ranges.emplace_back(start, end);
        };
        append(source.start, selection->start);
        for (auto cut = cuts.begin(); cut != cuts.end(); ++cut) {
            const auto next = std::next(cut);
            if (selection->events[cut->second] == id)
                append(cut->first, next == cuts.end() ? selection->end : next->first);
        }
        append(selection->end, source.end());
        if (ranges.size() == 1 && ranges.front() == std::make_pair(source.start, source.end())) continue;
        track->events.erase(std::find_if(track->events.begin(), track->events.end(),
            [id](const Event& event) { return event.id == id; }));
        for (const auto& [start, end] : ranges) {
            Event piece = source;
            piece.id = data.newId();
            piece.start = start;
            piece.offset += start - source.start;
            piece.length = end - start;
            piece.fadeIn = start == source.start ? std::min(source.fadeIn, piece.length) : 0;
            piece.fadeOut = end == source.end() ? std::min(source.fadeOut, piece.length) : 0;
            if (start < selection->end && selection->start < end) piece.groupId = 0;
            track->events.push_back(std::move(piece));
        }
    }
    deselectAll();
    commit();
    return true;
}

void Document::rippleAfter(const std::vector<std::pair<int, Time>>& cuts) {
    // cuts: (trackId, removedRangeEnd) with length encoded below
    (void)cuts;
}

void Document::deleteSelected() {
    if (selectedCount() == 0) return;
    checkpoint("Delete");
    for (auto& t : data.tracks) {
        std::vector<std::pair<Time, Time>> removed;  // (start, length)
        for (const auto& e : t.events)
            if (e.selected) removed.push_back({e.start, e.length});
        t.events.erase(std::remove_if(t.events.begin(), t.events.end(), [](const Event& e) { return e.selected; }),
                       t.events.end());
        if (autoRipple) {
            std::sort(removed.begin(), removed.end(),
                      [](const std::pair<Time, Time>& a, const std::pair<Time, Time>& b) { return a.first > b.first; });
            for (const auto& r : removed)
                for (auto& e : t.events)
                    if (e.start >= r.first + r.second) e.start -= r.second;
        }
    }
    commit();
}

void Document::trimStartToCursor() {
    Time c = snap(cursor);
    bool any = false;
    for (auto& t : data.tracks)
        for (auto& e : t.events)
            if (e.selected && c > e.start && c < e.end()) any = true;
    if (!any) return;
    checkpoint("Trim Start");
    for (auto& t : data.tracks)
        for (auto& e : t.events)
            if (e.selected && c > e.start && c < e.end()) {
                Time d = c - e.start;
                e.start = c;
                e.offset += d;
                e.length -= d;
                e.fadeIn = std::min(e.fadeIn, e.length);
            }
    commit();
}

void Document::trimEndToCursor() {
    Time c = snap(cursor);
    bool any = false;
    for (auto& t : data.tracks)
        for (auto& e : t.events)
            if (e.selected && c > e.start && c < e.end()) any = true;
    if (!any) return;
    checkpoint("Trim End");
    for (auto& t : data.tracks)
        for (auto& e : t.events)
            if (e.selected && c > e.start && c < e.end()) {
                e.length = c - e.start;
                e.fadeOut = std::min(e.fadeOut, e.length);
            }
    commit();
}

std::vector<Event> Document::edgePreview(int id, Edge edge, Time target) {
    const Event* source = findEvent(id);
    if (!source) return {};
    if (edge == Edge::FadeIn || edge == Edge::FadeOut) {
        Event e = *source;
        Time at = std::clamp(snap(target), e.start, e.end());
        if (edge == Edge::FadeIn) e.fadeIn = at - e.start;
        else e.fadeOut = e.end() - at;
        if (e.fadeIn == source->fadeIn && e.fadeOut == source->fadeOut) return {};
        return {e};
    }
    const bool left = edge == Edge::Start;
    const Time boundary = left ? source->start : source->end();
    Time delta = snap(target) - boundary;
    std::vector<Event> result;
    for (const auto& track : data.tracks) for (const auto& e : track.events) {
        if (e.id != id && (ignoreGrouping || !source->groupId ||
            e.groupId != source->groupId || (left ? e.start : e.end()) != boundary)) continue;
        const auto* media = data.findMedia(e.mediaId);
        if (!media && !e.title) return {};
        const bool still=e.title || media->isImage;
        Time minimum = std::min(e.length, frameTime());
        if (left) {
            Time available = still ? e.start : std::min(e.start, e.offset);
            delta = std::clamp(delta, -available, e.length - minimum);
        } else {
            delta = std::max(delta, minimum - e.length);
            if (!still)
                delta = std::min(delta, std::max<Time>(0, snap(media->duration) - e.offset - e.length));
        }
        result.push_back(e);
    }
    if (!delta) return {};
    for (auto& e : result) {
        if (left) {
            e.start += delta;
            e.offset = std::max<Time>(0, e.offset + delta);
            e.length -= delta;
        } else e.length += delta;
        e.fadeIn = std::min(e.fadeIn, e.length);
        e.fadeOut = std::min(e.fadeOut, e.length);
    }
    return result;
}

void Document::editEdge(int id, Edge edge, Time target) {
    auto changes = edgePreview(id, edge, target);
    if (changes.empty()) return;
    checkpoint(edge == Edge::Start || edge == Edge::End ? Ui::text("Recorte") : Ui::text("Fundido"));
    for (const auto& event : changes) *findEvent(event.id) = event;
    commit();
}

void Document::setEventGain(int id, double gain) {
    auto event = findEvent(id);
    gain = std::clamp(gain, 0.0, 1.0);
    if (!event || event->gain == gain) return;
    checkpoint("Clip level");
    event->gain = gain;
    commit();
}

void Document::setTrackVolumeDb(int id, double db) {
    auto* track = data.findTrack(id);
    if (!track || track->type != TrackType::Audio || !std::isfinite(db)) return;
    const double level = std::pow(10.0, std::clamp(db, minTrackVolumeDb, maxTrackVolumeDb) / 20.0);
    if (track->level == level) return;
    checkpoint(Ui::text("Volumen de pista"));
    track->level = level;
    commit();
}

bool Document::supportsClipColor(const Event& event) const {
    const auto* media = data.findMedia(event.mediaId);
    return !event.title && media && media->hasVideo;
}

void Document::setTrackColor(int id, QColor color, int linkedGroup) {
    const auto* source = data.findTrack(id);
    if (!source || !color.isValid()) return;
    color.setAlpha(255);
    std::vector<Track*> changedTracks;
    for (auto& track : data.tracks) {
        if (track.color == color) continue;
        const bool linked = linkedGroup && track.type != source->type &&
            std::any_of(track.events.begin(), track.events.end(), [linkedGroup](const Event& event) {
                return event.groupId == linkedGroup;
            });
        if (track.id == id || linked) changedTracks.push_back(&track);
    }
    if (changedTracks.empty()) return;
    checkpoint(Ui::text("Color de pista"));
    for (auto* track : changedTracks) track->color = color;
    commit();
}

void Document::copyClipColor(int id) {
    Track* track = nullptr;
    const auto* event = findEvent(id, &track);
    if (event && track->type == TrackType::Video && supportsClipColor(*event))
        m_copiedColor = event->color;
}

void Document::pasteClipColor(int id) {
    if (!m_copiedColor) return;
    Track* track = nullptr;
    auto* clicked = findEvent(id, &track);
    if (!clicked || track->type != TrackType::Video || !supportsClipColor(*clicked)) return;

    std::vector<Event*> targets;
    if (clicked->selected) {
        for (auto& candidate : data.tracks) {
            if (candidate.type != TrackType::Video) continue;
            for (auto& event : candidate.events) {
                if (event.selected && !(event.color == *m_copiedColor) && supportsClipColor(event))
                    targets.push_back(&event);
            }
        }
    } else if (!(clicked->color == *m_copiedColor)) {
        targets.push_back(clicked);
    }
    if (targets.empty()) return;

    checkpoint(Ui::text("Pegar corrección de color"));
    for (auto* event : targets) event->color = *m_copiedColor;
    commit();
}

void Document::trimToLoop() {
    if (!hasLoop() || selectedCount() == 0) return;
    checkpoint("Trim");
    for (auto& t : data.tracks) {
        for (auto& e : t.events) {
            if (!e.selected) continue;
            Time a = std::max(e.start, loopStart), b = std::min(e.end(), loopEnd);
            if (b <= a) { e.length = 0; continue; }
            e.offset += a - e.start;
            e.start = a;
            e.length = b - a;
            e.fadeIn = std::min(e.fadeIn, e.length);
            e.fadeOut = std::min(e.fadeOut, e.length);
        }
        t.events.erase(std::remove_if(t.events.begin(), t.events.end(), [](const Event& e) { return e.length <= 0; }),
                       t.events.end());
    }
    commit();
}

void Document::selectAll() {
    data.activeEventId = 0;
    for (auto& t : data.tracks)
        for (auto& e : t.events) e.selected = true;
    emit changed();
}

void Document::deselectAll() {
    data.activeEventId = 0;
    for (auto& t : data.tracks)
        for (auto& e : t.events) e.selected = false;
}

void Document::groupSelected() {
    if (selectedCount() < 2) return;
    checkpoint("Group");
    int g = data.newId();
    for (auto& t : data.tracks)
        for (auto& e : t.events)
            if (e.selected) e.groupId = g;
    commit();
}

bool Document::ungroupSelected() {
    Event* active = findEvent(data.activeEventId);
    if (!active || !active->selected || !active->groupId) return false;
    const int group = active->groupId;
    checkpoint("Remove From Group");
    active->groupId = 0;
    // Keep larger custom groups intact, but clear the other half of an A/V pair.
    Event* remaining = nullptr;
    int count = 0;
    for (auto& t : data.tracks) {
        for (auto& e : t.events) {
            e.selected = &e == active;
            if (e.groupId == group) {
                remaining = &e;
                ++count;
            }
        }
    }
    if (count == 1) remaining->groupId = 0;
    commit();
    return true;
}

void Document::moveSelectedBy(Time delta, int from, int to) {
    auto source=data.findTrack(from), target=data.findTrack(to);
    if (from!=to && (!source || !target || source->type!=target->type)) return;
    if (!selectedCount() || (!delta && from==to)) return;
    for (auto& t:data.tracks) for (auto& e:t.events)
        if (e.selected) delta=std::max(delta,-e.start);
    checkpoint("Move");
    for (auto& t:data.tracks) for (auto& e:t.events)
        if (e.selected) e.start+=delta;
    // A linked counterpart moves in time but stays on its own track.
    if (from!=to) {
        auto& events=source->events;
        for (const auto& e:events) if (e.selected) target->events.push_back(e);
        events.erase(std::remove_if(events.begin(),events.end(),[](const Event& e){return e.selected;}),events.end());
        selectedTrackId=to;
    }
    commit();
}

void Document::addMarker(QString name) {
    checkpoint(Ui::text("Marcador"));
    Marker m;
    m.time = snap(cursor);
    name = name.trimmed();
    m.name = name.isEmpty() ? QString::number(data.markers.size() + 1) : name.left(100);
    data.markers.push_back(m);
    std::stable_sort(data.markers.begin(), data.markers.end(),
              [](const Marker& a, const Marker& b) { return a.time < b.time; });
    commit();
}

void Document::renameMarker(int index, QString name) {
    if (index < 0 || index >= int(data.markers.size())) return;
    name = name.trimmed().left(100);
    auto& marker = data.markers[index];
    if (name.isEmpty() || marker.name == name) return;
    checkpoint(Ui::text("Renombrar marcador"));
    marker.name = name;
    commit();
}

void Document::deleteMarker(int index) {
    if (index < 0 || index >= int(data.markers.size())) return;
    checkpoint(Ui::text("Eliminar marcador"));
    data.markers.erase(data.markers.begin() + index);
    commit();
}

std::optional<Time> Document::adjacentMarker(bool forward) const {
    std::optional<Time> result;
    for (const auto& marker : data.markers) {
        const Time time = marker.time;
        if (forward ? (time > cursor && (!result || time < *result))
                    : (time < cursor && (!result || time > *result)))
            result = time;
    }
    return result;
}
void Document::copySelected() {
    m_clipboard.clear();
    for (int i = 0; i < int(data.tracks.size()); ++i)
        for (const auto& e : data.tracks[i].events)
            if (e.selected) m_clipboard.push_back({i, data.tracks[i].type, e});
}

void Document::cutSelected() {
    copySelected();
    deleteSelected();
}

void Document::paste() {
    if (m_clipboard.empty()) return;
    checkpoint("Paste");
    deselectAll();
    Time minStart = m_clipboard.front().ev.start;
    for (const auto& c : m_clipboard) minStart = std::min(minStart, c.ev.start);
    Time c0 = snap(cursor);
    std::map<int, int> groupMap;
    Time maxEnd = c0;
    for (const auto& c : m_clipboard) {
        int ti = c.trackOffset;
        if (ti >= int(data.tracks.size()) || data.tracks[ti].type != c.type) {
            ti = -1;
            for (int i = 0; i < int(data.tracks.size()); ++i)
                if (data.tracks[i].type == c.type) { ti = i; break; }
        }
        if (ti < 0) continue;
        Event e = c.ev;
        e.id = data.newId();
        e.start = c0 + (c.ev.start - minStart);
        e.selected = true;
        if (e.groupId) {
            auto it = groupMap.find(e.groupId);
            if (it == groupMap.end()) it = groupMap.emplace(e.groupId, data.newId()).first;
            e.groupId = it->second;
        }
        maxEnd = std::max(maxEnd, e.end());
        data.tracks[ti].events.push_back(e);
    }
    commit();
    setCursor(maxEnd);  // VEGAS moves the cursor to the end of the pasted events
}

void Document::undoEdit() {
    if (undo.undo(data)) { modified = true; commit(); }
}

void Document::redoEdit() {
    if (undo.redo(data)) { modified = true; commit(); }
}

static std::set<Time> editPoints(const Document& d) {
    std::set<Time> pts;
    pts.insert(0);
    for (const auto& t : d.data.tracks)
        for (const auto& e : t.events) {
            pts.insert(e.start);
            pts.insert(e.end());
        }
    for (const auto& m : d.data.markers) pts.insert(m.time);
    if (d.hasLoop()) {
        pts.insert(d.loopStart);
        pts.insert(d.loopEnd);
    }
    return pts;
}

Time Document::prevEditPoint(Time t) const {
    auto pts = editPoints(*this);
    Time best = 0;
    for (Time p : pts)
        if (p < t) best = p;
    return best;
}

Time Document::nextEditPoint(Time t) const {
    auto pts = editPoints(*this);
    for (Time p : pts)
        if (p > t) return p;
    return t;
}
