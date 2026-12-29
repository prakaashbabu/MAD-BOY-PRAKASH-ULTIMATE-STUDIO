"""
MAD BOY PRAKASH — 20-Zone Patcher Event Router
Image-Line VFX Script API. The script routes notes into 20 indexed Patcher Event
outputs by configurable pitch ranges. Each output index is zero-based.
"""
import flvfx as vfx


class RoutedVoice(vfx.Voice):
    parentVoice = None
    outputIndex = 0


def _output_for_note(note):
    note_number = int(round(note))
    for slot in range(20):
        group = "Slot " + str(slot + 1).zfill(2)
        low = int(vfx.context.form.getInputValue(group + ": Low"))
        high = int(vfx.context.form.getInputValue(group + ": High"))
        if low <= note_number <= high:
            return slot
    return -1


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
    for slot in range(20):
        group = "Slot " + str(slot + 1).zfill(2)
        low = int(slot * 132 / 20)
        high = int((slot + 1) * 132 / 20) - 1
        form.addGroup(group)
        form.addInputKnobInt("Low", low, 0, 131, hint="Lowest MIDI note routed to this output")
        form.addInputKnobInt("High", high, 0, 131, hint="Highest MIDI note routed to this output")
        form.endGroup()
    print("MAD BOY: 20-zone Event router loaded. Activate Event outputs 1–20 in Patcher.")
    return form
