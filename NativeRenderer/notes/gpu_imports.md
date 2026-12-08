# The executable's GPU and video imports

Listed by `tools/list_imports.py` from the player's eboot.bin, with names from shadPS4's NID table. Only API names, no code.

## libSceGnmDriver (97)

**Draws:** `sceGnmDrawIndex`, `sceGnmDrawIndexAuto`, `sceGnmDrawIndexIndirect`, `sceGnmDrawIndexIndirectCountMulti`, `sceGnmDrawIndexMultiInstanced`, `sceGnmDrawIndexOffset`, `sceGnmDrawIndirect`, `sceGnmDrawIndirectCountMulti`, `sceGnmDrawOpaqueAuto`

**Compute:** `sceGnmComputeWaitOnAddress`, `sceGnmComputeWaitSemaphore`, `sceGnmDispatchDirect`, `sceGnmDispatchIndirect`, `sceGnmDispatchIndirectOnMec`, `sceGnmDispatchInitDefaultHardwareState`, `sceGnmMapComputeQueue`, `sceGnmMapComputeQueueWithPriority`, `sceGnmUnmapComputeQueue`

**Shaders:** `sceGnmSetCsShaderWithModifier`, `sceGnmSetEmbeddedPsShader`, `sceGnmSetEmbeddedVsShader`, `sceGnmSetEsShader`, `sceGnmSetGsShader`, `sceGnmSetHsShader`, `sceGnmSetLsShader`, `sceGnmSetPsShader350`, `sceGnmSetVsShader`, `sceGnmUpdateGsShader`, `sceGnmUpdateHsShader`, `sceGnmUpdatePsShader350`, `sceGnmUpdateVsShader`

**Submission and flip:** `sceGnmAreSubmitsAllowed`, `sceGnmDingDong`, `sceGnmDingDongForWorkload`, `sceGnmInsertDingDongMarker`, `sceGnmInsertWaitFlipDone`, `sceGnmRequestFlipAndSubmitDone`, `sceGnmRequestFlipAndSubmitDoneForWorkload`, `sceGnmSubmitAndFlipCommandBuffers`, `sceGnmSubmitAndFlipCommandBuffersForWorkload`, `sceGnmSubmitCommandBuffers`, `sceGnmSubmitCommandBuffersForWorkload`, `sceGnmSubmitDone`, `sceGnmValidateOnSubmitEnabled`

**Everything else:** `sceGnmAddEqEvent`, `sceGnmBeginWorkload`, `sceGnmCreateWorkloadStream`, `sceGnmDebugHardwareStatus`, `sceGnmDeleteEqEvent`, `sceGnmDestroyWorkloadStream`, `sceGnmDisableMipStatsReport`, `sceGnmDrawInitDefaultHardwareState350`, `sceGnmDrawInitToDefaultContextState400`, `sceGnmDriverCaptureInProgress`, `sceGnmDriverTraceInProgress`, `sceGnmDriverTriggerCapture`, `sceGnmEndWorkload`, `sceGnmFlushGarlic`, `sceGnmGetEqEventType`, `sceGnmGetEqTimeStamp`, `sceGnmGetGpuBlockStatus`, `sceGnmGetGpuInfoStatus`, `sceGnmGetLastWaitedAddress`, `sceGnmGetNumTcaUnits`, `sceGnmGetOffChipTessellationBufferSize`, `sceGnmGetPhysicalCounterFromVirtualized`, `sceGnmGetProtectionFaultTimeStamp`, `sceGnmGetShaderProgramBaseAddress`, `sceGnmGetShaderStatus`, `sceGnmGetTheTessellationFactorRingBufferBaseAddress`, `sceGnmInsertPopMarker`, `sceGnmInsertPushColorMarker`, `sceGnmInsertPushMarker`, `sceGnmInsertSetColorMarker`, `sceGnmInsertSetMarker`, `sceGnmInsertThreadTraceMarker`, `sceGnmIsUserPaEnabled`, `sceGnmLogicalCuIndexToPhysicalCuIndex`, `sceGnmLogicalCuMaskToPhysicalCuMask`, `sceGnmLogicalTcaUnitToPhysical`, `sceGnmRequestMipStatsReportAndReset`, `sceGnmResetVgtControl`, `sceGnmSetGsRingSizes`, `sceGnmSetVgtControl`, `sceGnmSetWaveLimitMultipliers`, `sceGnmSetupMipStatsReport`, `sceGnmValidateDisableDiagnostics`, `sceGnmValidateDisableDiagnostics2`, `sceGnmValidateDispatchCommandBuffers`, `sceGnmValidateDrawCommandBuffers`, `sceGnmValidateGetDiagnosticInfo`, `sceGnmValidateGetDiagnostics`, `sceGnmValidateGetVersion`, `sceGnmValidateResetState`, `sceGnmValidationRegisterMemoryCheckCallback`, `sceRazorCaptureImmediate`, `sceRazorIsLoaded`

## libSceVideoOut (9)

`sceVideoOutAddFlipEvent`, `sceVideoOutClose`, `sceVideoOutGetFlipStatus`, `sceVideoOutOpen`, `sceVideoOutRegisterBuffers`, `sceVideoOutSetBufferAttribute`, `sceVideoOutSetFlipRate`, `sceVideoOutSetWindowModeMargins`, `sceVideoOutSubmitFlip`

## Imports by library

| Library | Functions |
|---|---|
| libc | 133 |
| libSceGnmDriver | 97 |
| libfmod | 1 |
| libkernel | 63 |
| libfmodstudio | 1 |
| libScePosix | 54 |
| libSceNpToolkit2 | 45 |
| libSceHttp | 23 |
| libSceUsbd | 21 |
| libSceFios2 | 15 |
| libSceNpManager | 14 |
| libScePad | 13 |
| libSceNet | 9 |
| libSceVideoOut | 9 |
| libSceVideodec2 | 9 |
| libSceNpCommerce | 7 |
| libSceNpTrophy | 7 |
| libSceAppContent | 6 |
| libScePlayGo | 6 |
| libSceSaveDataDialog | 5 |
| libSceUserService | 5 |
| libSceAudioOut | 4 |
| libSceMsgDialog | 4 |
| libSceNpAuth | 4 |
| libSceSaveData | 4 |
| libSceSystemService | 4 |
| libSceIme | 3 |
| libSceNetCtl | 2 |
| libSceRemoteplay | 2 |
| libSceSsl | 2 |
| libSceSysmodule | 2 |
| libSceVoice | 2 |
| libSceCommonDialog | 1 |
| libSceGameLiveStreaming | 1 |
| libSceRtc | 1 |
| libSceVideoRecording | 1 |
