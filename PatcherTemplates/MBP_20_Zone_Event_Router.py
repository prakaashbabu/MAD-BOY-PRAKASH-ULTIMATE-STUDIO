"""
LEGACY EXPERIMENT — Pitch-Zone Patcher Router (not used by FI 20-port routing)
Image-Line VFX Script API experiment. This script partitions ONE incoming note stream by pitch range.
It is not the FI 20-independent-port router and must not be used as a substitute for MIDI ports 1..20.
"""
import math
import flvfx as vfx


class RoutedVoice(vfx.Voice):
    parentVoice = None
    outputIndex = 0


MIDI_NOTE_MIN = 0
MIDI_NOTE_MAX = 127
SLOT_COUNT = 20


def _default_note_range(slot):
    if slot < 0 or slot >= SLOT_COUNT:
        return (0, -1)
    low = (slot * 128) // SLOT_COUNT
    high = ((slot + 1) * 128) // SLOT_COUNT - 1
    return (low, high)


def _finite_integer(value):
    """Convert a finite numeric control value; return None for malformed input."""
    if isinstance(value, bool):
        return None
    try:
        numeric = float(value)
    except (TypeError, ValueError, OverflowError):
        return None
    if not math.isfinite(numeric):
        return None
    return int(round(numeric))


def _matching_outputs(note):
    """Return every configured output covering this note.

    Overlapping or invalid ranges are never resolved by slot order: ambiguity
    is dropped so one note cannot silently trigger multiple instruments.
    Malformed host values are treated as invalid, never as a valid route.
    """
    note_number = _finite_integer(note)
    if note_number is None or note_number < MIDI_NOTE_MIN or note_number > MIDI_NOTE_MAX:
        return ()
    matches = []
    for slot in range(SLOT_COUNT):
        group = "Slot " + str(slot + 1).zfill(2)
        low = _finite_integer(vfx.context.form.getInputValue(group + ": Low"))
        high = _finite_integer(vfx.context.form.getInputValue(group + ": High"))
        if low is None or high is None:
            continue
        low = max(MIDI_NOTE_MIN, min(MIDI_NOTE_MAX, low))
        high = max(MIDI_NOTE_MIN, min(MIDI_NOTE_MAX, high))
        if low <= high and low <= note_number <= high:
            matches.append(slot)
    return tuple(matches)


def _output_for_note(note):
    matches = _matching_outputs(note)
    return matches[0] if len(matches) == 1 else -1

def onTriggerVoice(incomingVoice):
    output_index = _output_for_note(incomingVoice.note)
    if output_index < 0:
        return
    voice = RoutedVoice(incomingVoice)
    voice.parentVoice = incomingVoice
    voice.outputIndex = output_index
    voice.output = output_index
    voice.trigger()


def onTick():
    for voice in vfx.context.voices:
        voice.copyFrom(voice.parentVoice)
        voice.output = voice.outputIndex


def onReleaseVoice(incomingVoice):
    for voice in vfx.context.voices:
        if voice.parentVoice == incomingVoice:
            voice.release()


def createDialog():
    form = vfx.ScriptDialog(
        "MAD BOY PRAKASH — 20-Zone Router",
        "Set the MIDI note range for each of the 20 Patcher Event outputs. "
        "Connect output 1–20 to the corresponding instrument modules."
    )
    for slot in range(SLOT_COUNT):
        group = "Slot " + str(slot + 1).zfill(2)
        low, high = _default_note_range(slot)
        form.addGroup(group)
        form.addInputKnobInt("Low", low, MIDI_NOTE_MIN, MIDI_NOTE_MAX, hint="Lowest MIDI note routed to this output")
        form.addInputKnobInt("High", high, MIDI_NOTE_MIN, MIDI_NOTE_MAX, hint="Highest MIDI note routed to this output")
        form.endGroup()
    print("MAD BOY: 20-zone Event router loaded. Activate Event outputs 1–20 in Patcher.")
    return form
