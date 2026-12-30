"""
MAD BOY PRAKASH — 20-Zone Patcher Event Router
Image-Line VFX Script API. The script routes notes into 20 indexed Patcher Event
outputs by configurable pitch ranges. Each output index is zero-based.
"""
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


def _matching_outputs(note):
    """Return every configured output covering this note.

    Overlapping or invalid ranges are never resolved by slot order: ambiguity
    is dropped so one note cannot silently trigger multiple instruments.
    """
    note_number = int(round(note))
    if note_number < MIDI_NOTE_MIN or note_number > MIDI_NOTE_MAX:
        return ()
    matches = []
    for slot in range(SLOT_COUNT):
        group = "Slot " + str(slot + 1).zfill(2)
        low = max(MIDI_NOTE_MIN, min(MIDI_NOTE_MAX, int(vfx.context.form.getInputValue(group + ": Low"))))
        high = max(MIDI_NOTE_MIN, min(MIDI_NOTE_MAX, int(vfx.context.form.getInputValue(group + ": High"))))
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
