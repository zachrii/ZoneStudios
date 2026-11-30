// Zone Studios - application entry point
#include "MainComponent.h"
#include "Scanner.h"

class ZoneStudiosApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Zone Studios"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return true; }   // the plugin-scan helper is a second copy of the app

    void initialise (const juce::String& commandLine) override
    {
        // started as the plugin-scan helper? scan quietly, no window, no dock icon
        auto worker = std::make_unique<zs::PluginScanWorker>();
        if (worker->initialiseFromCommandLine (commandLine, zs::kScanProcessUID))
        {
           #if JUCE_MAC
            juce::Process::setDockIconVisible (false);
           #endif
            scanWorker = std::move (worker);
            return;
        }
        zs::installCrashHandler();
        zs::zlog ("Zone Studios " + getApplicationVersion() + " started");
        window = std::make_unique<MainWindow>();
    }
    void shutdown() override { if (window != nullptr) zs::zlog ("Zone Studios closed normally"); window = nullptr; scanWorker = nullptr; }

    void systemRequestedQuit() override
    {
        if (window == nullptr) { quit(); return; }
        auto* mc = window->main;
        if (! mc->hasUnsavedChanges()) { quit(); return; }
        juce::AlertWindow::showYesNoCancelBox (juce::MessageBoxIconType::QuestionIcon, "Save your project?",
            "You have unsaved changes. Save before quitting?", "Save", "Don't Save", "Cancel", nullptr,
            juce::ModalCallbackFunction::create ([mc] (int r)
            {
                if (r == 1) mc->saveAndThen ([] (bool ok) { if (ok) juce::JUCEApplication::quit(); });
                else if (r == 2) juce::JUCEApplication::quit();
            }));
    }

    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow() : DocumentWindow ("Zone Studios", juce::Colour (0xff070203), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            main = new zs::MainComponent();
            main->onTitleChanged = [this] (const juce::String& t) { if (getName() != t) setName (t); };
            setContentOwned (main, true);
            setResizable (true, true);
            // small or scaled laptop screens (1080p at 150% is only 1280 x 720): never be bigger than the usable screen
            const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            auto area = display != nullptr ? display->userArea : juce::Rectangle<int> (1280, 760);
            area = area.withTrimmedTop (36).reduced (8);      // room for the native title bar and borders
            setResizeLimits (juce::jmin (1280, area.getWidth()), juce::jmin (760, area.getHeight()), 6000, 4000);
            setBounds (area.withSizeKeepingCentre (juce::jmin (getWidth(), area.getWidth()), juce::jmin (getHeight(), area.getHeight())));
            setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
        zs::MainComponent* main = nullptr;
    };

private:
    std::unique_ptr<MainWindow> window;
    std::unique_ptr<zs::PluginScanWorker> scanWorker;
};

START_JUCE_APPLICATION (ZoneStudiosApp)
