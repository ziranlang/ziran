import type { Probes } from "./probes.ts";

// Indexed access to data dictionaries only. The oracle checks each pair
// against lib.dom and requires TS2322 on the incompatible assignment.
export function dom(p: Probes) {
  function fields(value: string, invalid: string, records: Record<string, string>) {
    for (const [owner, keys] of Object.entries(records)) {
      for (const key of keys.split(" ")) {
        p.field(owner, key, value, invalid);
      }
    }
  }
  fields('"max-bundle"', '"other"', { RTCConfiguration: "bundlePolicy" });
  fields('"relay"', '"other"', { RTCConfiguration: "iceTransportPolicy" });
  fields('"require"', '"other"', { RTCConfiguration: "rtcpMuxPolicy" });
  fields("1", '"1"', { RTCConfiguration: "iceCandidatePoolSize" });
  fields('[{urls: ["stun:example.org"]}]', "[{urls: 1}]", {
    RTCConfiguration: "iceServers"
  });
  fields("[]", "[42]", { RTCConfiguration: "certificates" });
  fields('["/item", {pathname: "/item"}]', "[42]", { URLPatternResult: "inputs" });
  fields('{id: "42", missing: undefined}', "{id: 42}", {
    URLPatternComponentResult: "groups"
  });
  p.result(
    "URLPatternResult.pathname",
    "hit.pathname",
    "URLPatternComponentResult",
    "hit: URLPatternResult",
    "string"
  );
  p.result(
    "RTCCertificate.expires",
    "cert.expires",
    "number",
    "cert: RTCCertificate",
    "string"
  );
  fields("true", "42", { PerformanceEventTiming: "cancelable" });
  fields("42", '"invalid"', {
    PerformanceEventTiming: "interactionId processingStart processingEnd"
  });
  p.result(
    "PerformanceEntry.startTime",
    "event.startTime",
    "number",
    "event: PerformanceEventTiming",
    "string"
  );
  p.result(
    "PerformanceEventTiming.target",
    "event.target",
    "Node | null",
    "event: PerformanceEventTiming",
    "string"
  );
  fields('"SHA-256"', "42", {
    EcdsaParams: "hash",
    HkdfParams: "hash",
    Pbkdf2Params: "hash",
    HmacKeyGenParams: "hash",
    HmacImportParams: "hash",
    RsaHashedImportParams: "hash"
  });
  fields("new Uint8Array(8)", '"invalid"', {
    PublicKeyCredentialCreationOptions: "challenge",
    PublicKeyCredentialRequestOptions: "challenge",
    PublicKeyCredentialUserEntity: "id",
    PublicKeyCredentialDescriptor: "id",
    AuthenticationExtensionsLargeBlobInputs: "write",
    AuthenticationExtensionsPRFValues: "first second",
    AesCbcParams: "iv",
    AesCtrParams: "counter",
    AesGcmParams: "iv additionalData",
    HkdfParams: "salt info",
    Pbkdf2Params: "salt",
    RsaKeyAlgorithm: "publicExponent"
  });
  p.result(
    "FileSystem.root",
    "fs.root",
    "FileSystemDirectoryEntry",
    "fs: FileSystem",
    "string"
  );
  p.result(
    "FileSystemDirectoryEntry.createReader",
    "dir.createReader()",
    "FileSystemDirectoryReader",
    "dir: FileSystemDirectoryEntry",
    "string"
  );
  p.result(
    "FileSystemEntry.fullPath",
    "file.fullPath",
    "string",
    "file: FileSystemFileEntry",
    "number"
  );
  p.result(
    "EcdhKeyDeriveParams.public",
    "params.public",
    "CryptoKey",
    "params: EcdhKeyDeriveParams",
    "string"
  );
  fields('"aac"', '"invalid"', { AacEncoderConfig: "format" });
  fields('"sample"', "42", {
    AuthenticationExtensionsClientInputs: "appid credentialProtectionPolicy",
    PublicKeyCredentialCreationOptionsJSON: "challenge",
    PublicKeyCredentialRequestOptionsJSON: "challenge",
    AddressErrors:
      "addressLine city country dependentLocality organization phone postalCode recipient region sortingCode",
    Algorithm: "name",
    AllAcceptedCredentialsOptions: "rpId userId",
    AnimationEventInit: "animationName pseudoElement",
    AudioConfiguration: "channels contentType",
    AuthenticationExtensionsLargeBlobInputsJSON: "support write",
    AuthenticationExtensionsLargeBlobOutputsJSON: "blob",
    AuthenticationExtensionsPRFValuesJSON: "first second",
    AuthenticatorAssertionResponseJSON:
      "authenticatorData clientDataJSON signature userHandle",
    AuthenticatorAttestationResponseJSON:
      "attestationObject authenticatorData clientDataJSON publicKey",
    BlobPropertyBag: "type",
    CloseEventInit: "reason",
    ConstrainBooleanOrDOMStringParameters: "exact ideal",
    ConstrainDOMStringParameters: "exact ideal",
    CookieInit: "domain name path value",
    CookieListItem: "name value",
    CookieStoreDeleteOptions: "domain name path",
    CookieStoreGetOptions: "name url",
    CurrentUserDetailsOptions: "displayName name rpId userId",
    EcKeyAlgorithm: "namedCurve",
    EcKeyGenParams: "namedCurve",
    EcKeyImportParams: "namedCurve",
    ElementDefinitionOptions: "extends",
    FontFaceDescriptors:
      "ascentOverride descentOverride featureSettings lineGapOverride stretch style unicodeRange variationSettings weight",
    GPUObjectDescriptorBase: "label",
    GPUShaderModuleDescriptor: "code",
    GetNotificationOptions: "tag",
    HashChangeEventInit: "newURL oldURL",
    IDBDatabaseInfo: "name",
    IDBObjectStoreParameters: "keyPath",
    ImageEncodeOptions: "type",
    KeyAlgorithm: "name",
    KeySystemTrackConfiguration: "robustness",
    LockInfo: "clientId name",
    MediaImage: "sizes src type",
    MediaKeySystemMediaCapability: "contentType encryptionScheme robustness",
    MediaKeysPolicy: "minHdcpVersion",
    MediaQueryListEventInit: "media",
    MediaRecorderOptions: "mimeType",
    MediaTrackSettings:
      "deviceId displaySurface echoCancellation facingMode groupId whiteBalanceMode",
    MultiCacheQueryOptions: "cacheName",
    NavigationPreloadState: "headerValue",
    OptionalEffectTiming: "easing",
    PayerErrors: "email name phone",
    PaymentCurrencyAmount: "currency value",
    PerformanceObserverInit: "type",
    PropertyDefinition: "initialValue name syntax",
    PublicKeyCredentialDescriptorJSON: "id type",
    PublicKeyCredentialEntity: "name",
    PublicKeyCredentialRpEntity: "id",
    PublicKeyCredentialUserEntityJSON: "displayName id name",
    RTCDTMFToneChangeEventInit: "tone",
    RTCDataChannelInit: "protocol",
    RTCDtlsFingerprint: "algorithm value",
    RTCEncodedFrameMetadata: "mimeType",
    RTCIceCandidateInit: "candidate sdpMid usernameFragment",
    RTCIceCandidatePairStats: "localCandidateId remoteCandidateId transportId",
    RTCIceServer: "credential urls username",
    RTCInboundRtpStreamStats:
      "decoderImplementation mid playoutId remoteId trackIdentifier",
    RTCLocalSessionDescriptionInit: "sdp",
    RTCPeerConnectionIceErrorEventInit: "address errorText url",
    RTCRtcpParameters: "cname",
    RTCRtpCodec: "mimeType sdpFmtpLine",
    RTCRtpCodingParameters: "rid",
    RTCRtpHeaderExtensionCapability: "uri",
    RTCRtpHeaderExtensionParameters: "uri",
    RTCRtpStreamStats: "codecId kind transportId",
    RTCSessionDescriptionInit: "sdp",
    RTCStats: "id",
    RTCTransportStats:
      "dtlsCipher iceLocalUsernameFragment localCertificateId remoteCertificateId selectedCandidatePairId srtpCipher tlsVersion",
    RegistrationOptions: "scope",
    RsaOtherPrimesInfo: "d r t",
    SanitizerAttributeNamespace: "name namespace",
    SanitizerElementNamespace: "name namespace",
    SecurityPolicyViolationEventInit:
      "blockedURI documentURI effectiveDirective originalPolicy referrer sample sourceFile violatedDirective",
    SpeechRecognitionErrorEventInit: "message",
    TransitionEventInit: "propertyName pseudoElement",
    URLPatternInit:
      "baseURL hash hostname password pathname port protocol search username",
    UnknownCredentialOptions: "credentialId rpId",
    VideoConfiguration: "contentType scalabilityMode",
    WebGLContextEventInit: "statusMessage",
    WebTransportCloseInfo: "reason",
    WorkerOptions: "name",
    CanvasFilters: "filter",
    CanvasShadowStyles: "shadowColor",
    CanvasTextDrawingStyles: "font letterSpacing wordSpacing",
    GPUObjectBase: "label"
  });
  fields("17", '"invalid"', {
    AesCtrParams: "length",
    AesGcmParams: "tagLength",
    Pbkdf2Params: "iterations",
    HmacKeyGenParams: "length",
    HmacImportParams: "length",
    HmacKeyAlgorithm: "length",
    RsaKeyAlgorithm: "modulusLength",
    AesDerivedKeyParams: "length",
    AesKeyAlgorithm: "length",
    AesKeyGenParams: "length",
    AnalyserOptions: "fftSize maxDecibels minDecibels smoothingTimeConstant",
    AnimationEventInit: "elapsedTime",
    AudioBufferOptions: "length numberOfChannels sampleRate",
    AudioConfiguration: "bitrate samplerate",
    AudioContextOptions: "latencyHint sampleRate",
    AudioDataCopyToOptions: "frameCount frameOffset planeIndex",
    AudioNodeOptions: "channelCount",
    AudioTimestamp: "contextTime performanceTime",
    AuthenticatorAttestationResponseJSON: "publicKeyAlgorithm",
    BiquadFilterOptions: "Q detune frequency gain",
    CSSNumericType: "angle flex frequency length percent resolution time",
    ChannelMergerOptions: "numberOfInputs",
    ChannelSplitterOptions: "numberOfOutputs",
    CloseEventInit: "code",
    ConstantSourceOptions: "offset",
    ConstrainDoubleRange: "exact ideal",
    ConstrainULongRange: "exact ideal",
    CookieInit: "expires",
    DOMMatrix2DInit: "a b c d e f m11 m12 m21 m22 m41 m42",
    DOMMatrixInit: "m13 m14 m23 m24 m31 m32 m33 m34 m43 m44",
    DOMPointInit: "w x y z",
    DOMRectInit: "height width x y",
    DelayOptions: "delayTime maxDelayTime",
    DeviceMotionEventAccelerationInit: "x y z",
    DeviceMotionEventRotationRateInit: "alpha beta gamma",
    DeviceOrientationEventInit: "alpha beta gamma",
    DocumentTimelineOptions: "originTime",
    DoubleRange: "max min",
    DynamicsCompressorOptions: "attack knee ratio release threshold",
    FilePropertyBag: "lastModified",
    GPUBufferBindingLayout: "minBindingSize",
    GPUBufferDescriptor: "size usage",
    GPUColorDict: "a b g r",
    GPUExtent3DDict: "depthOrArrayLayers height width",
    GPUMultisampleState: "count mask",
    GPUOrigin2DDict: "x y",
    GPUOrigin3DDict: "x y z",
    GPUQuerySetDescriptor: "count",
    GPURenderPassLayout: "sampleCount",
    GPUSamplerDescriptor: "lodMaxClamp lodMinClamp maxAnisotropy",
    GPUTexelCopyBufferLayout: "bytesPerRow offset rowsPerImage",
    GPUTextureViewDescriptor:
      "arrayLayerCount baseArrayLayer baseMipLevel mipLevelCount usage",
    GPUVertexAttribute: "offset shaderLocation",
    GainOptions: "gain",
    GamepadEffectParameters:
      "duration leftTrigger rightTrigger startDelay strongMagnitude weakMagnitude",
    IDBDatabaseInfo: "version",
    IDBVersionChangeEventInit: "newVersion oldVersion",
    IdleRequestOptions: "timeout",
    ImageBitmapOptions: "resizeHeight resizeWidth",
    ImageDecodeOptions: "frameIndex",
    ImageEncodeOptions: "quality",
    MediaPositionState: "duration playbackRate position",
    MediaRecorderOptions: "audioBitsPerSecond bitsPerSecond videoBitsPerSecond",
    MediaSessionActionDetails: "seekOffset seekTime",
    MediaSettingsRange: "max min step",
    MediaTrackSettings:
      "aspectRatio channelCount frameRate height sampleRate sampleSize width zoom",
    OfflineAudioContextOptions: "length numberOfChannels sampleRate",
    OptionalEffectTiming: "delay endDelay iterationStart iterations playbackRate",
    OpusEncoderConfig: "complexity frameDuration packetlossperc",
    PannerOptions:
      "coneInnerAngle coneOuterAngle coneOuterGain maxDistance orientationX orientationY orientationZ positionX positionY positionZ refDistance rolloffFactor",
    PhotoSettings: "imageHeight imageWidth",
    PlaneLayout: "offset stride",
    PositionOptions: "maximumAge timeout",
    ProgressEventInit: "loaded total",
    PublicKeyCredentialParameters: "alg",
    QueuingStrategyInit: "highWaterMark",
    RTCCertificateExpiration: "expires",
    RTCDataChannelInit: "id maxPacketLifeTime maxRetransmits",
    RTCEncodedAudioFrameMetadata: "sequenceNumber",
    RTCEncodedFrameMetadata: "payloadType rtpTimestamp synchronizationSource",
    RTCEncodedVideoFrameMetadata:
      "frameId height spatialIndex temporalIndex timestamp width",
    RTCErrorInit:
      "httpRequestStatusCode receivedAlert sctpCauseCode sdpLineNumber sentAlert",
    RTCIceCandidateInit: "sdpMLineIndex",
    RTCIceCandidatePairStats:
      "availableIncomingBitrate availableOutgoingBitrate bytesDiscardedOnSend bytesReceived bytesSent consentRequestsSent currentRoundTripTime lastPacketReceivedTimestamp lastPacketSentTimestamp packetsDiscardedOnSend packetsReceived packetsSent requestsReceived requestsSent responsesReceived responsesSent totalRoundTripTime",
    RTCInboundRtpStreamStats:
      "audioLevel bytesReceived concealedSamples concealmentEvents estimatedPlayoutTimestamp fecBytesReceived fecPacketsDiscarded fecPacketsReceived fecSsrc firCount frameHeight frameWidth framesAssembledFromMultiplePackets framesDecoded framesDropped framesPerSecond framesReceived framesRendered freezeCount headerBytesReceived insertedSamplesForDeceleration jitterBufferDelay jitterBufferEmittedCount jitterBufferMinimumDelay jitterBufferTargetDelay keyFramesDecoded lastPacketReceivedTimestamp nackCount packetsDiscarded pauseCount pliCount qpSum removedSamplesForAcceleration retransmittedBytesReceived retransmittedPacketsReceived rtxSsrc silentConcealedSamples totalAssemblyTime totalAudioEnergy totalDecodeTime totalFreezesDuration totalInterFrameDelay totalPausesDuration totalProcessingDelay totalSamplesDuration totalSamplesReceived totalSquaredInterFrameDelay",
    RTCPeerConnectionIceErrorEventInit: "errorCode port",
    RTCReceivedRtpStreamStats: "jitter packetsLost packetsReceived",
    RTCRtpCodec: "channels clockRate",
    RTCRtpCodecParameters: "payloadType",
    RTCRtpContributingSource: "audioLevel rtpTimestamp source timestamp",
    RTCRtpEncodingParameters: "maxBitrate maxFramerate scaleResolutionDownBy",
    RTCRtpHeaderExtensionParameters: "id",
    RTCRtpStreamStats: "ssrc",
    RTCSentRtpStreamStats: "bytesSent packetsSent",
    RTCStats: "timestamp",
    RTCTransportStats:
      "bytesReceived bytesSent packetsReceived packetsSent selectedCandidatePairChanges",
    ReadableStreamBYOBReaderReadOptions: "min",
    RsaPssParams: "saltLength",
    ScrollToOptions: "left top",
    SecurityPolicyViolationEventInit: "columnNumber lineNumber statusCode",
    StereoPannerOptions: "pan",
    StorageEstimate: "quota usage",
    SvcOutputMetadata: "temporalLayerId",
    TextEncoderEncodeIntoResult: "read written",
    TransitionEventInit: "elapsedTime",
    ULongRange: "max min",
    VideoConfiguration: "bitrate framerate height width",
    VideoEncoderEncodeOptionsForAvc: "quantizer",
    VideoFrameCallbackMetadata:
      "captureTime expectedDisplayTime height mediaTime presentationTime presentedFrames processingDuration receiveTime rtpTimestamp width",
    WebTransportCloseInfo: "closeCode",
    WebTransportErrorOptions: "streamErrorCode",
    WebTransportSendOptions: "sendOrder",
    CanvasCompositing: "globalAlpha",
    CanvasShadowStyles: "shadowBlur shadowOffsetX shadowOffsetY"
  });
  fields('["one"]', "42", {
    AllAcceptedCredentialsOptions: "allAcceptedCredentialIds",
    AuthenticatorAttestationResponseJSON: "transports",
    MutationObserverInit: "attributeFilter",
    PerformanceObserverInit: "entryTypes",
    PublicKeyCredentialDescriptorJSON: "transports",
    ReportingObserverOptions: "types"
  });
  fields("true", '"invalid"', {
    AssignedNodesOptions: "flatten",
    AudioConfiguration: "spatialRendering",
    AuthenticationExtensionsClientInputs:
      "credProps enforceCredentialProtectionPolicy hmacCreateSecret minPinLength",
    AuthenticationExtensionsLargeBlobInputsJSON: "read",
    AuthenticationExtensionsLargeBlobOutputsJSON: "supported written",
    AuthenticatorSelectionCriteria: "requireResidentKey",
    CSSMatrixComponentOptions: "is2D",
    CacheQueryOptions: "ignoreMethod ignoreSearch ignoreVary",
    CanvasRenderingContext2DSettings: "alpha desynchronized willReadFrequently",
    CheckVisibilityOptions:
      "checkOpacity checkVisibilityCSS contentVisibilityAuto opacityProperty visibilityProperty",
    ClientQueryOptions: "includeUncontrolled",
    CloseEventInit: "wasClean",
    ConstrainBooleanParameters: "exact ideal",
    ContentVisibilityAutoStateChangeEventInit: "skipped",
    CookieInit: "partitioned",
    CookieStoreDeleteOptions: "partitioned",
    CredentialPropertiesOutput: "rk",
    DOMMatrixInit: "is2D",
    DeviceOrientationEventInit: "absolute",
    EventInit: "bubbles cancelable composed",
    EventListenerOptions: "capture",
    EventSourceInit: "withCredentials",
    FileSystemCreateWritableOptions: "keepExistingData",
    FileSystemFlags: "create exclusive",
    FileSystemGetDirectoryOptions: "create",
    FileSystemGetFileOptions: "create",
    FileSystemRemoveOptions: "recursive",
    FocusOptions: "focusVisible preventScroll",
    GPUBufferBindingLayout: "hasDynamicOffset",
    GPUBufferDescriptor: "mappedAtCreation",
    GPUMultisampleState: "alphaToCoverageEnabled",
    GPUPrimitiveState: "unclippedDepth",
    GPURenderBundleEncoderDescriptor: "depthReadOnly stencilReadOnly",
    GPURequestAdapterOptions: "forceFallbackAdapter",
    GPUTextureBindingLayout: "multisampled",
    GetAnimationsOptions: "subtree",
    GetRootNodeOptions: "composed",
    IDBIndexParameters: "multiEntry unique",
    IDBObjectStoreParameters: "autoIncrement",
    ImageBitmapRenderingContextSettings: "alpha",
    ImageDecodeOptions: "completeFramesOnly",
    MIDIOptions: "software sysex",
    MediaCapabilitiesInfo: "powerEfficient smooth supported",
    MediaQueryListEventInit: "matches",
    MediaSessionActionDetails: "fastSeek",
    MediaTrackSettings: "autoGainControl backgroundBlur noiseSuppression torch",
    MediaTrackSupportedConstraints:
      "aspectRatio autoGainControl backgroundBlur channelCount deviceId displaySurface echoCancellation facingMode frameRate groupId height noiseSuppression sampleRate sampleSize width",
    MutationObserverInit:
      "attributeOldValue attributes characterData characterDataOldValue childList subtree",
    NavigationPreloadState: "enabled",
    OpusEncoderConfig: "usedtx useinbandfec",
    PageTransitionEventInit: "persisted",
    PaymentOptions:
      "requestPayerEmail requestPayerName requestPayerPhone requestShipping",
    PerformanceObserverInit: "buffered",
    PeriodicWaveConstraints: "disableNormalization",
    PhotoSettings: "redEyeReduction",
    PointerLockOptions: "unadjustedMovement",
    PositionOptions: "enableHighAccuracy",
    ProgressEventInit: "lengthComputable",
    PropertyDefinition: "inherits",
    RTCDataChannelInit: "negotiated ordered",
    RTCIceCandidatePairStats: "nominated",
    RTCOfferOptions: "iceRestart offerToReceiveAudio offerToReceiveVideo",
    RTCRtcpParameters: "reducedSize",
    RTCRtpEncodingParameters: "active",
    RTCRtpHeaderExtensionParameters: "encrypted",
    ReadableStreamIteratorOptions: "preventCancel",
    ReportingObserverOptions: "buffered",
    SVGBoundingBoxOptions: "clipped fill markers stroke",
    TextDecodeOptions: "stream",
    TextDecoderOptions: "fatal ignoreBOM",
    URLPatternOptions: "ignoreCase",
    ValidityStateFlags:
      "badInput customError patternMismatch rangeOverflow rangeUnderflow stepMismatch tooLong tooShort typeMismatch valueMissing",
    VideoConfiguration: "hasAlphaChannel",
    WebGLContextAttributes:
      "alpha antialias depth desynchronized failIfMajorPerformanceCaveat premultipliedAlpha preserveDrawingBuffer stencil xrCompatible",
    CanvasImageSmoothing: "imageSmoothingEnabled"
  });
  fields('"f32"', '"invalid"', { AudioDataCopyToOptions: "format" });
  fields('"clamped-max"', '"invalid"', { AudioNodeOptions: "channelCountMode" });
  fields('"discrete"', '"invalid"', { AudioNodeOptions: "channelInterpretation" });
  fields('"cross-platform"', '"invalid"', {
    AuthenticatorSelectionCriteria: "authenticatorAttachment"
  });
  fields('"discouraged"', '"invalid"', {
    AuthenticatorSelectionCriteria: "residentKey userVerification"
  });
  fields('"annexb"', '"invalid"', { AvcEncoderConfig: "format" });
  fields('"allpass"', '"invalid"', { BiquadFilterOptions: "type" });
  fields('"native"', '"invalid"', { BlobPropertyBag: "endings" });
  fields('"angle"', '"invalid"', { CSSNumericType: "percentHint" });
  fields('"display-p3"', '"invalid"', {
    CanvasRenderingContext2DSettings: "colorSpace",
    ImageDataSettings: "colorSpace"
  });
  fields('"all"', '"invalid"', {
    ClientQueryOptions: "type",
    GPUTextureViewDescriptor: "aspect",
    RegistrationOptions: "updateViaCache"
  });
  fields('"attachment"', '"invalid"', { ClipboardItemOptions: "presentationStyle" });
  fields('"lax"', '"invalid"', { CookieInit: "sameSite" });
  fields('"optional"', '"invalid"', { FontFaceDescriptors: "display" });
  fields('"auto"', '"invalid"', {
    FullscreenOptions: "navigationUI",
    PhotoSettings: "fillLightMode",
    ScrollOptions: "behavior",
    CanvasTextDrawingStyles: "textRendering"
  });
  fields('"constant"', '"invalid"', { GPUBlendComponent: "dstFactor srcFactor" });
  fields('"max"', '"invalid"', { GPUBlendComponent: "operation" });
  fields('"read-only-storage"', '"invalid"', { GPUBufferBindingLayout: "type" });
  fields('"extended"', '"invalid"', { GPUCanvasToneMapping: "mode" });
  fields('"internal"', '"invalid"', { GPUPipelineErrorInit: "reason" });
  fields('"none"', '"invalid"', {
    GPUPrimitiveState: "cullMode",
    ImageBitmapOptions: "colorSpaceConversion imageOrientation premultiplyAlpha",
    OptionalEffectTiming: "fill",
    CanvasTextDrawingStyles: "fontKerning"
  });
  fields('"ccw"', '"invalid"', { GPUPrimitiveState: "frontFace" });
  fields('"uint16"', '"invalid"', {
    GPUPrimitiveState: "stripIndexFormat",
    GPUVertexAttribute: "format"
  });
  fields('"line-list"', '"invalid"', { GPUPrimitiveState: "topology" });
  fields('"occlusion"', '"invalid"', { GPUQuerySetDescriptor: "type" });
  fields("[null]", '"invalid"', { GPURenderPassLayout: "colorFormats" });
  fields('"astc-10x10-unorm"', '"invalid"', {
    GPURenderPassLayout: "depthStencilFormat",
    GPUStorageTextureBindingLayout: "format",
    GPUTextureViewDescriptor: "format"
  });
  fields('"high-performance"', '"invalid"', {
    GPURequestAdapterOptions: "powerPreference",
    WebGLContextAttributes: "powerPreference"
  });
  fields('"comparison"', '"invalid"', { GPUSamplerBindingLayout: "type" });
  fields('"clamp-to-edge"', '"invalid"', {
    GPUSamplerDescriptor: "addressModeU addressModeV addressModeW"
  });
  fields('"always"', '"invalid"', {
    GPUSamplerDescriptor: "compare",
    GPUStencilFaceState: "compare"
  });
  fields('"linear"', '"invalid"', {
    GPUSamplerDescriptor: "magFilter minFilter mipmapFilter",
    PannerOptions: "distanceModel"
  });
  fields('"zero"', '"invalid"', { GPUStencilFaceState: "depthFailOp failOp passOp" });
  fields('"read-only"', '"invalid"', { GPUStorageTextureBindingLayout: "access" });
  fields('"1d"', '"invalid"', {
    GPUStorageTextureBindingLayout: "viewDimension",
    GPUTextureBindingLayout: "viewDimension",
    GPUTextureViewDescriptor: "dimension"
  });
  fields('"depth"', '"invalid"', { GPUTextureBindingLayout: "sampleType" });
  fields('"strict"', '"invalid"', { IDBTransactionOptions: "durability" });
  fields("[3]", '"invalid"', {
    IIRFilterOptions: "feedback feedforward",
    RTCEncodedFrameMetadata: "contributingSources",
    RTCEncodedVideoFrameMetadata: "dependencies"
  });
  fields('"high"', '"invalid"', {
    ImageBitmapOptions: "resizeQuality",
    RTCRtpEncodingParameters: "networkPriority priority",
    CanvasImageSmoothing: "imageSmoothingQuality"
  });
  fields('"rgba-float16"', '"invalid"', { ImageDataSettings: "pixelFormat" });
  fields('"exclusive"', '"invalid"', { LockInfo: "mode" });
  fields('"nexttrack"', '"invalid"', { MediaSessionActionDetails: "action" });
  fields('"alternate"', '"invalid"', { OptionalEffectTiming: "direction" });
  fields('"sample"', "{}", { OptionalEffectTiming: "duration" });
  fields('"ogg"', '"invalid"', { OpusEncoderConfig: "format" });
  fields('"HRTF"', '"invalid"', { PannerOptions: "panningModel" });
  fields('"delivery"', '"invalid"', { PaymentOptions: "shippingType" });
  fields('"push"', '"invalid"', { PermissionDescriptor: "name" });
  fields('"public-key"', '"invalid"', { PublicKeyCredentialParameters: "type" });
  fields('"data-channel-failure"', '"invalid"', { RTCErrorInit: "errorDetail" });
  fields('"failed"', '"invalid"', {
    RTCIceCandidatePairStats: "state",
    RTCTransportStats: "dtlsState iceState"
  });
  fields('"answer"', '"invalid"', {
    RTCLocalSessionDescriptionInit: "type",
    RTCSessionDescriptionInit: "type"
  });
  fields('"candidate-pair"', '"invalid"', { RTCStats: "type" });
  fields('"client"', '"invalid"', { RTCTransportStats: "dtlsRole" });
  fields('"unknown"', '"invalid"', { RTCTransportStats: "iceRole" });
  fields('"byob"', '"invalid"', { ReadableStreamGetReaderOptions: "mode" });
  fields('"classic"', '"invalid"', {
    RegistrationOptions: "type",
    WorkerOptions: "type"
  });
  fields('"border-box"', '"invalid"', { ResizeObserverOptions: "box" });
  fields('"nearest"', '"invalid"', { ScrollIntoViewOptions: "block inline" });
  fields('"enforce"', '"invalid"', { SecurityPolicyViolationEventInit: "disposition" });
  fields('"aborted"', '"invalid"', { SpeechRecognitionErrorEventInit: "error" });
  fields('"background"', '"invalid"', {
    TaskControllerInit: "priority",
    TaskPriorityChangeEventInit: "previousPriority"
  });
  fields("false", '"invalid"', { VideoColorSpaceInit: "fullRange" });
  fields('"bt470bg"', '"invalid"', { VideoColorSpaceInit: "matrix primaries" });
  fields('"bt709"', '"invalid"', { VideoColorSpaceInit: "transfer" });
  fields('"srgb"', '"invalid"', { VideoConfiguration: "colorGamut transferFunction" });
  fields('"smpteSt2086"', '"invalid"', { VideoConfiguration: "hdrMetadataType" });
  fields('"session"', '"invalid"', { WebTransportErrorOptions: "source" });
  fields('"include"', '"invalid"', {
    WorkerOptions: "credentials",
    WorkletOptions: "credentials"
  });
  fields('"color"', '"invalid"', { CanvasCompositing: "globalCompositeOperation" });
  fields('"inherit"', '"invalid"', { CanvasTextDrawingStyles: "direction" });
  fields('"normal"', '"invalid"', {
    CanvasTextDrawingStyles: "fontStretch fontVariantCaps"
  });
  fields('"center"', '"invalid"', { CanvasTextDrawingStyles: "textAlign" });
  fields('"alphabetic"', '"invalid"', { CanvasTextDrawingStyles: "textBaseline" });
}
