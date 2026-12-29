# name=MAD BOY PRAKASH - Routing Bridge
# url=https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm

import channels
import general
import mixer
import midi
import plugins

PREVIEW_CC = 20
APPLY_CC = 21
MAX_INSTRUMENT_DESTINATIONS = 20
MAX_MIXER_TRACKS = 125
SUPPORTED_CHANNEL_TYPES = (midi.CT_Sampler, midi.CT_Hybrid, midi.CT_GenPlug)
_pending_preview = None


def _log(message):
    print("[MAD BOY ROUTING] " + str(message))


def _selected_channels():
    result = []
    offset = 0
    while offset < 256:
        # Use group-relative indices for compatibility with older host APIs.
        index = channels.selectedChannel(1, offset)
        if index < 0:
            break
        if index not in result:
            result.append(index)
        offset += 1
    return result


def _plugin_name(index):
    try:
        return plugins.getPluginName(index)
    except Exception:
        return "Plugin name unavailable"


def _build_preview():
    target_track = mixer.trackNumber()
    if target_track < 0:
        raise RuntimeError("Select a valid destination Mixer Track first.")
    selected = _selected_channels()
    if not selected:
        raise RuntimeError("Select one or more Channel Rack instruments first.")
    if len(selected) > MAX_INSTRUMENT_DESTINATIONS:
        raise RuntimeError("Select no more than 20 instruments per routing batch.")
    if target_track >= MAX_MIXER_TRACKS:
        raise RuntimeError("The selected Mixer destination is outside the available track range.")

    items, skipped = [], []
    for index in selected:
        channel_type = channels.getChannelType(index)
        channel_name = channels.getChannelName(index)
        if channel_type not in SUPPORTED_CHANNEL_TYPES:
            skipped.append(channel_name)
            continue
        items.append({
            "index": index,
            "name": channel_name,
            "channel_type": channel_type,
            "plugin": _plugin_name(index),
            "from_track": channels.getTargetFxTrack(index),
            # Each selected instrument receives its own consecutive Mixer destination.
            # Unsupported channel types do not consume a destination slot.
            "to_track": target_track + len(items),
        })
    if not items:
        raise RuntimeError("No supported instrument channels were selected.")
    if target_track + len(items) > MAX_MIXER_TRACKS:
        raise RuntimeError("Not enough consecutive Mixer tracks remain for all selected instruments.")
    return {
        "items": items, "skipped": skipped,
        "selected": selected, "target_track": target_track,
    }


def _same_preview(preview):
    if preview is None or mixer.trackNumber() != preview["target_track"]:
        return False
    if _selected_channels() != preview["selected"]:
        return False
    for item in preview["items"]:
        index = item["index"]
        if channels.getTargetFxTrack(index) != item["from_track"]:
            return False
        if channels.getChannelType(index) != item["channel_type"]:
            return False
        if channels.getChannelName(index) != item["name"]:
            return False
        if _plugin_name(index) != item["plugin"]:
            return False
    return True


def preview_routing():
    global _pending_preview
    try:
        preview = _build_preview()
        _pending_preview = preview
        target_name = mixer.getTrackName(preview["target_track"])
        _log("PREVIEW ONLY — no project changes have been made.")
        _log("Destination range begins at Mixer " + str(preview["target_track"]) + " — " + target_name)
        _log("Each supported instrument receives a distinct consecutive Mixer destination.")
        for item in preview["items"]:
            _log(item["name"] + " [" + item["plugin"] + "]: Mixer "
                 + str(item["from_track"]) + " -> " + str(item["to_track"]))
        for name in preview["skipped"]:
            _log("Skipped unsupported channel type: " + name)
        _log("Send MIDI CC " + str(APPLY_CC) + " to apply this exact preview.")
    except Exception as exc:
        _pending_preview = None
        _log("Preview failed: " + str(exc))


def apply_preview():
    global _pending_preview
    preview = _pending_preview
    if preview is None:
        _log("Nothing to apply. Run Preview (CC 20) first.")
        return
    try:
        if not _same_preview(preview):
            _pending_preview = None
            _log("Preview expired. Instrument, selection, route or destination changed; no changes made.")
            return
    except Exception as exc:
        _pending_preview = None
        _log("Could not revalidate preview. No changes made: " + str(exc))
        return

    # Older host scripting APIs may not expose the setter/safety guard.
    if not hasattr(channels, "setTargetFxTrack"):
        _log("No channel-to-Mixer setter in this host API. Preview only; no changes made.")
        return
    if not hasattr(general, "safeToEdit"):
        _log("No safeToEdit guard in this host API. Preview only; no changes made.")
        return
    try:
        if general.safeToEdit() != 1:
            _log("FL Studio is not currently safe to edit. No changes made.")
            return
        general.saveUndo("MAD BOY PRAKASH - Route selected channels", 0)
    except Exception as exc:
        _log("Could not establish a safe edit/Undo point. No changes made: " + str(exc))
        return

    changed = []
    try:
        for item in preview["items"]:
            index = item["index"]
            channels.setTargetFxTrack(index, item["to_track"])
            changed.append(item)
            actual_track = channels.getTargetFxTrack(index)
            if actual_track != item["to_track"]:
                raise RuntimeError("Host did not confirm routing for " + item["name"])
    except Exception as exc:
        restore_failures = []
        for item in reversed(changed):
            try:
                channels.setTargetFxTrack(item["index"], item["from_track"])
                if channels.getTargetFxTrack(item["index"]) != item["from_track"]:
                    restore_failures.append(item["name"])
            except Exception:
                restore_failures.append(item["name"])
        _pending_preview = None
        if restore_failures:
            _log("Apply failed; restoration could not be verified for: " + ", ".join(restore_failures))
            _log("Use FL Studio Undo History immediately to recover the project.")
        else:
            _log("Apply failed; original routes were restored and verified. Undo point remains available.")
        _log("Failure: " + str(exc))
        return

    _pending_preview = None
    _log("Applied and verified " + str(len(changed)) + " independent instrument-to-Mixer route(s). Undo point created.")
    _log("This separates audio Mixer destinations; it does not create independent MIDI output buses or Patcher Map cables.")


def OnInit():
    try:
        api_version = general.getVersion()
    except Exception:
        api_version = "unknown"
    _log("Loaded. MIDI scripting API version: " + str(api_version))
    _log("Select instruments and a Mixer destination. CC 20 = Preview; CC 21 = Apply.")
    if not hasattr(channels, "setTargetFxTrack") or not hasattr(general, "safeToEdit"):
        _log("Host API is inspection-only for this bridge; routing edits are disabled.")


def OnDeInit():
    global _pending_preview
    _pending_preview = None


def OnControlChange(event):
    if event.controlNum == PREVIEW_CC and event.controlVal > 0:
        event.handled = True
        preview_routing()
    elif event.controlNum == APPLY_CC and event.controlVal > 0:
        event.handled = True
        apply_preview()
