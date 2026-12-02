#pragma once
// Portable literal: compile this on every platform, not only JUCE_WINDOWS.
namespace skellpreset::voice {
inline constexpr char speechScript[]=R"SKELLPS(
$ErrorActionPreference='Stop'
[Console]::OutputEncoding=[System.Text.UTF8Encoding]::new($false)
$r=$null
try {
  Add-Type -AssemblyName System.Speech
  $r=New-Object System.Speech.Recognition.SpeechRecognitionEngine
  $r.LoadGrammar((New-Object System.Speech.Recognition.DictationGrammar))
  # Constrained vocabulary hints are deliberately review-only.
  try {
    if($encodedNames.Length -gt 0) {
      $names=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($encodedNames)).Split([char]10)
      $phrases=New-Object 'System.Collections.Generic.List[string]'
      foreach($name in $names){
        if($name -match '^[a-z0-9][a-z0-9 ]{0,47}$'){
          $phrases.Add(('load '+$name))
          $phrases.Add(('make me sound like '+$name))
        }
      }
      if($phrases.Count -gt 0){
        $choices=New-Object System.Speech.Recognition.Choices
        $choices.Add($phrases.ToArray())
        $builder=New-Object System.Speech.Recognition.GrammarBuilder
        $builder.Culture=$r.RecognizerInfo.Culture
        $builder.Append($choices)
        $grammar=New-Object System.Speech.Recognition.Grammar($builder)
        $grammar.Name='SkellArtist'
        $r.LoadGrammar($grammar)
      }
    }
  } catch {}
  $r.SetInputToDefaultAudioDevice()
  $r.InitialSilenceTimeout=[TimeSpan]::FromSeconds(5)
  $r.BabbleTimeout=[TimeSpan]::FromSeconds(5)
  $r.EndSilenceTimeout=[TimeSpan]::FromMilliseconds(700)
  $x=$r.Recognize([TimeSpan]::FromSeconds(8))
  if($null -eq $x -or $x.Text.Length -gt 256) {
    [Console]::WriteLine('NONE')
  } else {
    $confidence=$x.Confidence
    if($x.Grammar.Name -eq 'SkellArtist'){$confidence=[Math]::Min($confidence,0.84)}
    $score=$confidence.ToString('0.000000',[Globalization.CultureInfo]::InvariantCulture)
    [Console]::WriteLine(('OK|'+$score+'|'+$x.Text))
  }
} catch {
  [Console]::WriteLine('UNAVAILABLE')
} finally {
  if($null -ne $r){$r.Dispose()}
}
)SKELLPS";
} // namespace skellpreset::voice
