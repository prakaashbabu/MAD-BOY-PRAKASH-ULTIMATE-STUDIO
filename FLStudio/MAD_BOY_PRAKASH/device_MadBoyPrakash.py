# name=MAD BOY PRAKASH - Routing Bridge
# url=https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm

import channels
import general
import mixer
import midi
import plugins

PREVIEW_CC = 20
APPLY_CC = 21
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


def _build_preview():
    target_track = mixer.trackNumber()
    if target_track < 0 or target_track >= mixer.getTrackCount():
        raise RuntimeError("Select a valid destination Mixer Track first.")
    selected = _selected_channels()
    if not selected:
        raise RuntimeError("Select one or more Channel Rack instruments first.")

    items, skipped = [], []
    for index in selected:
        if channels.getChannelType(index) not in SUPPORTED_CHANNEL_TYPES:
            skipped.append(channels.getChannelName(index))
            continue
        try:
            plugin_name = plugins.getPluginName(index)
        except Exception:
            plugin_name = "Plugin name unavailable"
        items.append({
            "index": index,
            "name": channels.getChannelName(index),
            "plugin": plugin_name,
            "from_track": channels.getTargetFxTrack(index),
            "to_track": target_track,
        })
    if not items:
        raise RuntimeError("No supported instrument channels were selected.")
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
        if channels.getTargetFxTrack(item["index"]) != item["from_track"]:
            return False
    return True


def preview_routing():
    global _pending_preview
    try:
        preview = _build_preview()
        _pending_preview = preview
        target_name = mixer.getTrackName(preview["target_track"])
        _log("PREVIEW ONLY — no project changes have been made.")
        _log("Destination: Mixer " + str(preview["target_track"]) + " — " + target_name)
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
    if not _same_preview(preview):
        _pending_preview = None
        _log("Preview expired. Preview again; no changes made.")
        return
    # Older host scripting APIs may not expose the setter/safety guard.
    if not hasattr(channels, "setTargetFxTrack"):
        _log("No channel-to-Mixer setter in this host API. Preview only; no changes made.")
        return
    if not hasattr(general, "safeToEdit"):
        _log("No safeToEdit guard in this host API. Preview only; no changes made.")
        return
    if general.safeToEdit() != 1:
        _log("FL Studio is not currently safe to edit. No changes made.")
        return

    general.saveUndo("MAD BOY PRAKASH - Route selected channels", 0)
    changed = []
    try:
        for item in preview["items"]:
            channels.setTargetFxTrack(item["index"], item["to_track"])
            changed.append(item)
    except Exception as exc:
        for item in reversed(changed):
            try:
                channels.setTargetFxTrack(item["index"], item["from_track"])
            except Exception:
                pass
        _pending_preview = None
        _log("Apply failed; best-effort route restoration attempted. Check Undo History. " + str(exc))
        return

    _pending_preview = None
    _log("Applied " + str(len(changed)) + " channel route(s). Undo point created.")
    _log("Patcher Map modules/cables are not modified by this script.")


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
