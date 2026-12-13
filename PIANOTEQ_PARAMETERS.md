# Pianoteq parameters exposed by the LV2 plugin

All 215 parameters the headless plugin accepts (as LV2 patch messages, value 0..1),
with what Pianoteq **Stage** allows: **123 editable**, 92 locked
(a locked parameter ignores changes). Values are those of the preset "Steinway B Warm".

- **On a knob**: already on the module's first knob page (Delay Mix is the `DelMix`
  parameter of whichever effect slot holds the preset's delay).
- Effect slots are generic: the labels in *italics* are what this preset puts in each slot;
  another preset can fill the slot with a different effect and parameter meanings.

## Main (8 of 9 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Condition | `condition` | editable | 0 | **on a knob** |
| Dynamics | `dynamics` | editable | 0.414141 | **on a knob** |
| Volume | `volume` | editable | 0.727273 |  |
| Velocity Offset | `velocity_offset` | editable | 0.5 |  |
| Post Effect Gain | `post_effect_gain` | editable | 0.4625 |  |
| Morphing | `morphing` | locked | 0 |  |
| Equalizer Switch | `equalizer_switch` | editable | 1 | Off=0 / On=1 |
| Aftertouch | `aftertouch` | editable | 0 |  |
| Diapason | `diapason` | editable | 0.5 |  |

## Tuning (1 of 5 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Pitch Bend | `pitch_bend` | editable | 0.5 |  |
| Unison Width | `unison` | locked | 0.5 |  |
| Octave Stretching | `octave_stretching` | locked | 0.357927 |  |
| Unison Balance | `unison_balance` | locked | 0.5 |  |
| Direct Sound Duration | `direct_sound` | locked | 0.5 |  |

## Output / microphones (28 of 78 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Stereo Width | `stereo_width` | editable | 0.5 |  |
| Bus 1 Volume | `bus_1_volume` | editable | 0.75 |  |
| Bus 1 Pan | `bus_1_pan` | editable | 0.5 |  |
| Lid Position | `lid_position` | locked | 1 |  |
| Mic Level Compensation | `mic_level_compensation` | locked | 0 | Off=0 / On=1 |
| Mic Delay Compensation | `mic_delay_compensation` | locked | 0 | Off=0 / On=1 |
| Head X position | `head_x` | locked | 0.633333 |  |
| Head Y position | `head_y` | locked | 0.46 |  |
| Head Z position | `head_z` | locked | 0.75 |  |
| Head Diameter | `head_diameter` | locked | 0.2 |  |
| Head Angle | `head_angle` | locked | 0.5 |  |
| Mic 1 Mic Switch | `mic_1_mic_switch` | editable | 1 | Off=0 / On=1 |
| Mic 1 X position | `mic_1_x` | locked | 0.8425 |  |
| Mic 1 Y position | `mic_1_y` | locked | 0.793333 |  |
| Mic 1 Z position | `mic_1_z` | locked | 0.75 |  |
| Mic 1 Azimuth | `mic_1_azimuth` | locked | 0 |  |
| Mic 1 Elevation | `mic_1_elevation` | locked | 0.5 |  |
| Mic 1 Bus 1 Volume | `mic_1_bus_1_volume` | editable | 0.729167 |  |
| Mic 1 Bus 1 Pan | `mic_1_bus_1_pan` | editable | 0 |  |
| Mic 2 Mic Switch | `mic_2_mic_switch` | editable | 1 | Off=0 / On=1 |
| Mic 2 X position | `mic_2_x` | locked | 0.84375 |  |
| Mic 2 Y position | `mic_2_y` | locked | 0.633333 |  |
| Mic 2 Z position | `mic_2_z` | locked | 0.75 |  |
| Mic 2 Azimuth | `mic_2_azimuth` | locked | 0.625 |  |
| Mic 2 Elevation | `mic_2_elevation` | locked | 0.5 |  |
| Mic 2 Bus 1 Volume | `mic_2_bus_1_volume` | editable | 0.833333 |  |
| Mic 2 Bus 1 Pan | `mic_2_bus_1_pan` | editable | 1 |  |
| Mic 3 Mic Switch | `mic_3_mic_switch` | editable | 1 | Off=0 / On=1 |
| Mic 3 X position | `mic_3_x` | locked | 0.56 |  |
| Mic 3 Y position | `mic_3_y` | locked | 0.723333 |  |
| Mic 3 Z position | `mic_3_z` | locked | 0.51 |  |
| Mic 3 Azimuth | `mic_3_azimuth` | locked | 0.815784 |  |
| Mic 3 Elevation | `mic_3_elevation` | locked | 1 |  |
| Mic 3 Bus 1 Volume | `mic_3_bus_1_volume` | editable | 0.3125 |  |
| Mic 3 Bus 1 Pan | `mic_3_bus_1_pan` | editable | 0.15667 |  |
| Mic 4 Mic Switch | `mic_4_mic_switch` | editable | 1 | Off=0 / On=1 |
| Mic 4 X position | `mic_4_x` | locked | 0.576667 |  |
| Mic 4 Y position | `mic_4_y` | locked | 0.706667 |  |
| Mic 4 Z position | `mic_4_z` | locked | 0.51 |  |
| Mic 4 Azimuth | `mic_4_azimuth` | locked | 0.813889 |  |
| Mic 4 Elevation | `mic_4_elevation` | locked | 0.252778 |  |
| Mic 4 Bus 1 Volume | `mic_4_bus_1_volume` | editable | 0.3125 |  |
| Mic 4 Bus 1 Pan | `mic_4_bus_1_pan` | editable | 0.84333 |  |
| Mic 5 Mic Switch | `mic_5_mic_switch` | editable | 0 | Off=0 / On=1 |
| Mic 5 X position | `mic_5_x` | locked | 0.756667 |  |
| Mic 5 Y position | `mic_5_y` | locked | 0.64 |  |
| Mic 5 Z position | `mic_5_z` | locked | 0.7825 |  |
| Mic 5 Azimuth | `mic_5_azimuth` | locked | 0.5 |  |
| Mic 5 Elevation | `mic_5_elevation` | locked | 0.5 |  |
| Mic 5 Bus 1 Volume | `mic_5_bus_1_volume` | editable | 0.437715 |  |
| Mic 5 Bus 1 Pan | `mic_5_bus_1_pan` | editable | 0.5 |  |
| Mic 6 Mic Switch | `mic_6_mic_switch` | editable | 0 | Off=0 / On=1 |
| Mic 6 X position | `mic_6_x` | locked | 0.82 |  |
| Mic 6 Y position | `mic_6_y` | locked | 0.193333 |  |
| Mic 6 Z position | `mic_6_z` | locked | 0.71 |  |
| Mic 6 Azimuth | `mic_6_azimuth` | locked | 0.333333 |  |
| Mic 6 Elevation | `mic_6_elevation` | locked | 0.5 |  |
| Mic 6 Bus 1 Volume | `mic_6_bus_1_volume` | editable | 0 |  |
| Mic 6 Bus 1 Pan | `mic_6_bus_1_pan` | editable | 0.5 |  |
| Mic 7 Mic Switch | `mic_7_mic_switch` | editable | 0 | Off=0 / On=1 |
| Mic 7 X position | `mic_7_x` | locked | 0.383333 |  |
| Mic 7 Y position | `mic_7_y` | locked | 0.73 |  |
| Mic 7 Z position | `mic_7_z` | locked | 0.86 |  |
| Mic 7 Azimuth | `mic_7_azimuth` | locked | 0.5 |  |
| Mic 7 Elevation | `mic_7_elevation` | locked | 0.5 |  |
| Mic 7 Bus 1 Volume | `mic_7_bus_1_volume` | editable | 0 |  |
| Mic 7 Bus 1 Pan | `mic_7_bus_1_pan` | editable | 0.5 |  |
| Mic 8 Mic Switch | `mic_8_mic_switch` | editable | 0 | Off=0 / On=1 |
| Mic 8 X position | `mic_8_x` | locked | 0.756667 |  |
| Mic 8 Y position | `mic_8_y` | locked | 0.806667 |  |
| Mic 8 Z position | `mic_8_z` | locked | 0.8325 |  |
| Mic 8 Azimuth | `mic_8_azimuth` | locked | 0.5 |  |
| Mic 8 Elevation | `mic_8_elevation` | locked | 0.5 |  |
| Mic 8 Bus 1 Volume | `mic_8_bus_1_volume` | editable | 0 |  |
| Mic 8 Bus 1 Pan | `mic_8_bus_1_pan` | editable | 0.5 |  |
| Sound Speed | `sound_speed` | editable | 0.5 |  |
| Wall distance | `wall_distance` | locked | 0 |  |
| Lid | `lid` | locked | 1 | Off=0 / On=1 |

## Voicing (2 of 21 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Hammer Noise | `hammer_noise` | locked | 0.310345 |  |
| Hammer Hardness | `hammer_hardness` | locked | 0.5 |  |
| Hammer Hardness Piano | `hammer_hardness_piano` | locked | 0.5 |  |
| Hammer Hardness Mezzo | `hammer_hardness_mezzo` | locked | 0.476087 |  |
| Hammer Hardness Forte | `hammer_hardness_forte` | locked | 0.46875 |  |
| Spectrum Profile 1 | `profil_1` | locked | 0.5 |  |
| Spectrum Profile 2 | `profil_2` | locked | 0.5 |  |
| Spectrum Profile 3 | `profil_3` | locked | 0.5 |  |
| Spectrum Profile 4 | `profil_4` | locked | 0.5 |  |
| Spectrum Profile 5 | `profil_5` | locked | 0.5 |  |
| Spectrum Profile 6 | `profil_6` | locked | 0.5016 |  |
| Spectrum Profile 7 | `profil_7` | locked | 0.5 |  |
| Spectrum Profile 8 | `profil_8` | locked | 0.5 |  |
| Hammer Tone | `hammer_tone` | locked | 0.55 |  |
| Strike Point | `strike_point` | locked | 0.564575 |  |
| Pinch Harmonic Point | `pinch_harmonic_point` | locked | 1 |  |
| Pickup Symmetry | `pickup_symmetry` | locked | 0 |  |
| Pickup Distance | `pickup_distance` | locked | 0.444444 |  |
| Soft Level | `soft_level` | locked | 0.3 |  |
| Clavinet Low Mic | `clavinet_low_mic` | editable | 1 |  |
| Clavinet High Mic | `clavinet_high_mic` | editable | 1 |  |

## Pedals (16 of 16 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Sustain Pedal | `sustain_pedal` | editable | 0 |  |
| Soft Pedal | `soft_pedal` | editable | 0 |  |
| Sostenuto Pedal | `sostenuto_pedal` | editable | 0 |  |
| Harmonic Pedal | `harmonic_pedal` | editable | 0 |  |
| Rattle Pedal | `rattle_pedal` | editable | 0 |  |
| Buff Stop Pedal | `lute_stop_pedal` | editable | 0 |  |
| Celeste Pedal | `celeste_pedal` | editable | 0 |  |
| Mozart Rail | `mozart_rail` | editable | 0 |  |
| Super Sostenuto | `super_sostenuto` | editable | 0 |  |
| Pinch Harmonic Pedal | `pinch_harmonic_pedal` | editable | 0 |  |
| Glissando Pedal | `glissando_pedal` | editable | 0 | Off=0 / On=1 |
| Thunder Pedal | `thunder_pedal` | editable | 0 |  |
| Harpsichord Register 1 | `harpsichord_register_1` | editable | 1 | Off=0 / On=1 |
| Harpsichord Register 2 | `harpsichord_register_2` | editable | 0 | Off=0 / On=1 |
| Harpsichord Register 3 | `harpsichord_register_3` | editable | 0 | Off=0 / On=1 |
| Reversed Sustain | `reversed_sustain` | editable | 0 |  |

## Design (0 of 12 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Impedance | `impedance` | locked | 0.5 |  |
| Impedance Cutoff | `impedance_cutoff` | locked | 0.5 |  |
| Impedance Slope | `q_factor` | locked | 0.5 |  |
| String Length | `string_length` | locked | 0.424582 |  |
| Sympathetic Resonance | `sympathetic_resonance` | locked | 0.5 |  |
| Duplex Scale Resonance | `duplex_scale_resonance` | locked | 0.5 |  |
| Quadratic Effect | `quadratic_effect` | locked | 0.569824 |  |
| Hammer Tine Noise | `hammer_tine_noise` | locked | 0.5 |  |
| Blooming Energy | `blooming_energy` | locked | 0 |  |
| Blooming Inertia | `blooming_inertia` | locked | 0.5 |  |
| External Audio Mix | `external_audio_mix` | locked | 1 |  |
| External Audio Tone | `external_audio_tone` | locked | 1 |  |

## Bounce (8 of 8 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Bounce Switch | `bounce_switch` | editable | 0 | Off=0 / On=1 |
| Bounce Delay | `bounce_delay` | editable | 0.5 |  |
| Bounce Sync | `bounce_sync` | editable | 0 | Off=0 / On=1 |
| Bounce Sync Speed | `bounce_sync_speed` | editable | 0.448276 | 16d=0 / 16=0.0344828 / 16t=0.0689655 / 8d=0.103448 / 8=0.137931 / 8t=0.172414 / 4d=0.206897 / 4=0.241379 / 4t=0.275862 / 2d=0.310345 / 2=0.344828 / 2t=0.37931 / 1d=0.413793 / 1=0.448276 / 1t=0.482759 / 1/2d=0.517241 / 1/2=0.551724 / 1/2t=0.586207 / 1/4d=0.62069 / 1/4=0.655172 / 1/4t=0.689655 / 1/8d=0.724138 / 1/8=0.758621 / 1/8t=0.793103 / 1/16d=0.827586 / 1/16=0.862069 / 1/16t=0.896552 / 1/32d=0.931035 / 1/32=0.965517 / 1/32t=1 |
| Bounce Velocity Sensitivity | `bounce_velocity_sensitivity` | editable | 0.5 |  |
| Bounce Delay Loss | `bounce_delay_loss` | editable | 0.5 |  |
| Bounce Velocity Loss | `bounce_velocity_loss` | editable | 0.5 |  |
| Bounce Humanization | `bounce_humanization` | editable | 0.5 |  |

## Effect slot 1 (9 of 9 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Eff 1 Switch | `effect_1_switch` | editable | 1 | Off=0 / On=1 |
| Eff 1 DelMix | `effect_1_param_1` | editable | 0.06 |  |
| Eff 1 DelTime | `effect_1_param_2` | editable | 0.178453 |  |
| Eff 1 DelFb | `effect_1_param_3` | editable | 0 |  |
| Eff 1 DelTone | `effect_1_param_4` | editable | 0.25 |  |
| Eff 1 DelPol | `effect_1_param_5` | editable | 1 | Off=0 / On=1 |
| Eff 1 DelPing | `effect_1_param_6` | editable | 0 | Off=0 / On=1 |
| Eff 1 Param 7 | `effect_1_param_7` | editable | 0 |  |
| Eff 1 Param 8 | `effect_1_param_8` | editable | 0 |  |

## Effect slot 2 (9 of 9 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Eff 2 Switch | `effect_2_switch` | editable | 1 | Off=0 / On=1 |
| Eff 2 PEQ1F | `effect_2_param_1` | editable | 0.145162 |  |
| Eff 2 PEQ1G | `effect_2_param_2` | editable | 0.38 |  |
| Eff 2 PEQ1Q | `effect_2_param_3` | editable | 0.75 |  |
| Eff 2 PEQ1T | `effect_2_param_4` | editable | 0 |  |
| Eff 2 PEQ2F | `effect_2_param_5` | editable | 0.619757 |  |
| Eff 2 PEQ2G | `effect_2_param_6` | editable | 0.54 |  |
| Eff 2 PEQ2Q | `effect_2_param_7` | editable | 0.36928 |  |
| Eff 2 PEQ2T | `effect_2_param_8` | editable | 0 |  |

## Effect slot 3 (9 of 9 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Eff 3 Switch | `effect_3_switch` | editable | 0 | Off=0 / On=1 |
| Eff 3 PEQ1F | `effect_3_param_1` | editable | 0.209397 |  |
| Eff 3 PEQ1G | `effect_3_param_2` | editable | 0.52 |  |
| Eff 3 PEQ1Q | `effect_3_param_3` | editable | 0.461274 |  |
| Eff 3 PEQ1T | `effect_3_param_4` | editable | 0.428571 |  |
| Eff 3 PEQ2F | `effect_3_param_5` | editable | 0.290324 |  |
| Eff 3 PEQ2G | `effect_3_param_6` | editable | 0.5 |  |
| Eff 3 PEQ2Q | `effect_3_param_7` | editable | 0.738561 |  |
| Eff 3 PEQ2T | `effect_3_param_8` | editable | 0 |  |

## Reverb (8 of 10 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Reverb Switch | `reverb_switch` | editable | 1 | Off=0 / On=1 |
| Reverb Duration | `reverb_duration` | editable | 0.295953 | **on a knob** |
| Reverb Mix | `reverb_mix` | editable | 0.52 | **on a knob** |
| Room Dimensions | `room_dimensions` | editable | 0.288889 |  |
| Reverb Pre-delay | `reverb_pre_delay` | editable | 0.446302 |  |
| Reverb Early Reflections | `reverb_early_reflections` | editable | 0.5 |  |
| Reverb Tone | `reverb_tone` | editable | 0.6 | **on a knob** |
| Reverb Envelope | `reverb_envelope` | locked | 1 |  |
| Reverb Resampling | `reverb_resampling` | locked | 0.5 |  |
| Reverb Highpass Cutoff | `reverb_highpass_cutoff` | editable | 0 | **on a knob** |

## Limiter (4 of 4 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Limiter Switch | `limiter_switch` | editable | 1 | Off=0 / On=1 |
| Limiter Sharpness | `limiter_sharpness` | editable | 0.5 |  |
| Limiter Threshold | `limiter_threshold` | editable | 0.8 |  |
| Limiter Gain | `limiter_gain` | editable | 0.833333 |  |

## Action (5 of 8 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Mute | `mute` | editable | 0 |  |
| Damper Noise | `damper_noise` | editable | 0.5 |  |
| Damper Position | `damper_position` | locked | 0.681574 |  |
| Last Damper | `last_damper` | locked | 0.6875 |  |
| Pedal Noise | `pedal_noise` | editable | 0.454862 |  |
| Key Release Noise | `key_release_noise` | editable | 0.5 |  |
| Damping Duration | `damping_duration` | locked | 0.5 |  |
| Keyboard Range Switch | `keyboard_range_switch` | editable | 0 | Off=0 / On=1 |

## Note effects (11 of 12 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| NFX Lfo Shape | `nfx_lfo_shape` | editable | 0.5 |  |
| NFX Lfo Skew | `nfx_lfo_skew` | editable | 0.5 |  |
| NFX Lfo Rate | `nfx_lfo_rate` | editable | 0.4 |  |
| NFX Lfo Phase | `nfx_lfo_phase` | editable | 0.25 |  |
| NFX Lfo Phase Locked | `nfx_lfo_phase_locked` | editable | 0 | Off=0 / On=1 |
| NFX Onset Duration | `nfx_onset_duration` | editable | 0 |  |
| NFX Vibrato | `nfx_vibrato` | editable | 0 |  |
| NFX Vibrato Offset | `nfx_vibrato_offset` | editable | 0.5 |  |
| NFX Tremolo Depth | `nfx_tremolo_depth` | editable | 0 |  |
| NFX Tremolo Phase | `nfx_tremolo_phase` | editable | 0 |  |
| Attack Envelope | `attack_envelope` | editable | 0 |  |
| Smear | `smear` | locked | 0 |  |

## Guitar (5 of 5 editable in Stage)

| Parameter | LV2 symbol | Stage | Value | Notes |
|---|---|---|---|---|
| Virtuosity | `virtuosity` | editable | 0.5 |  |
| Fret | `fret` | editable | 0 |  |
| Guitar Legato | `guitar_legato` | editable | 0 |  |
| Guitar easy fingering | `guitar_easy_fingering` | editable | 1 | Off=0 / On=1 |
| Guitar Body | `guitar_body` | editable | 0 |  |
