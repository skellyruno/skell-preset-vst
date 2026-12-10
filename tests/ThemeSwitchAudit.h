#pragma once

// Opt-in message-thread benchmark of the real editor. It separates the theme
// callback from its first software repaint; no screenshot or audio is written.
inline bool auditThemeSwitch(SkellPresetAudioProcessor& processor,
                             SkellPresetAudioProcessorEditor& editor,
                             const juce::File& folder) {
    if(folder.createDirectory().failed())return false;
    juce::Array<juce::var> measurements;
    std::vector<float> parameters;
    for(auto* parameter:processor.getParameters())parameters.push_back(parameter->getValue());
    bool cacheReused=true;
    for(const int scale:{70,100,125})for(const int view:{0,1,2}){
        editor.configureForScreenshot(0,view==0?0:1,view==2);
        const int w=juce::roundToInt(1168.f*scale/100.f),h=juce::roundToInt(688.f*scale/100.f);
        editor.setSize(w,h);
        juce::Image image(juce::Image::ARGB,w,h,true,juce::SoftwareImageType());
        auto paint=[&]{juce::Graphics graphics(image);editor.paintEntireComponent(graphics,true);};
        paint();
        constexpr int sequence[]{2,0,2,0,2,0,2,0,3,0,2,3,0,2};
        for(int iteration=0;iteration<(int)std::size(sequence);++iteration){
            const int theme=sequence[iteration];
            const auto cacheBefore=editor.stageCacheBuildsForScreenshot();
            const auto start=juce::Time::getMillisecondCounterHiRes();
            editor.setThemeForScreenshot(theme);
            const auto changed=juce::Time::getMillisecondCounterHiRes();
            paint();
            const auto finished=juce::Time::getMillisecondCounterHiRes();
            auto* row=new juce::DynamicObject;
            row->setProperty("scale_percent",scale);row->setProperty("view",view);
            row->setProperty("iteration",iteration);row->setProperty("theme",theme);
            row->setProperty("handler_ms",changed-start);row->setProperty("first_paint_ms",finished-changed);
            const auto builds=editor.stageCacheBuildsForScreenshot()-cacheBefore;
            row->setProperty("stage_image_builds",(int)builds);
            if(iteration>=2 && iteration!=8)cacheReused&=builds==0;
            measurements.add(juce::var(row));
        }
    }
    // Navigation may change mode, but all sound parameters must stay identical.
    bool unchanged=true;
    for(int i=0;i<processor.getParameters().size();++i){
        auto* parameter=processor.getParameters()[i];
        if(auto* identified=dynamic_cast<juce::AudioProcessorParameterWithID*>(parameter))
            if(identified->paramID=="mode")continue;
        unchanged&=parameter->getValue()==parameters[(size_t)i];
    }
    auto* result=new juce::DynamicObject;
    result->setProperty("description","Actual JUCE editor; 48 kHz/512 prepared, no audio callback; software first repaint, not physical host frame timing");
    result->setProperty("audio_parameters_unchanged",unchanged);
    result->setProperty("warmed_stage_cache_reused",cacheReused);
    result->setProperty("measurements",juce::var(measurements));
    return folder.getChildFile("theme-switch.json").replaceWithText(juce::JSON::toString(juce::var(result)))&&unchanged&&cacheReused;
}
