#pragma once
#include <JuceHeader.h>
#include "Future/OfficeRuntime.h"

namespace mbp::office
{
class OfficeWorkspaceComponent final : public juce::Component, private juce::Timer
{
public:
    explicit OfficeWorkspaceComponent(OfficeRuntime& runtime);
    void resized() override;
    void paint(juce::Graphics&) override;

private:
    void timerCallback() override;
    void refreshTasks();
    void refreshSelectedTask();
    static juce::String statusName(TaskStatus status);

    OfficeRuntime& officeRuntime;
    juce::ComboBox assigneeChoice, taskChoice, priorityChoice;
    juce::TextEditor taskTitle, taskInstructions, taskReport, reviewNote;
    juce::TextButton delegateButton { "SEND TO BOSS-2" }, refreshButton { "REFRESH" },
        statusButton { "ASK STATUS" }, approveButton { "APPROVE" }, reviseButton { "RETURN FOR REVISION" };
    juce::Label statusLabel;
    juce::String selectedTaskId;
};
}
