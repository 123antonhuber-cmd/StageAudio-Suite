import CoreAudioKit
import CoreMIDI
import Flutter
import UIKit
import UniformTypeIdentifiers

@main
@objc class AppDelegate: FlutterAppDelegate, FlutterImplicitEngineDelegate {
  private var midiBridge: StageBookIosMidiBridge?
  private var fileBridge: StageBookIosFileBridge?

  override func application(
    _ application: UIApplication,
    didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]?
  ) -> Bool {
    return super.application(application, didFinishLaunchingWithOptions: launchOptions)
  }

  func didInitializeImplicitFlutterEngine(_ engineBridge: FlutterImplicitEngineBridge) {
    GeneratedPluginRegistrant.register(with: engineBridge.pluginRegistry)
    if let registrar = engineBridge.pluginRegistry.registrar(forPlugin: "StageBookIosMidiBridge") {
      midiBridge = StageBookIosMidiBridge(messenger: registrar.messenger())
      fileBridge = StageBookIosFileBridge(messenger: registrar.messenger())
    }
  }
}

/// Native iPadOS/iOS security-scoped folder picker so StageBook can read
/// BandHelper backup folders from "On My iPad", iCloud Drive, or USB drives.
final class StageBookIosFileBridge: NSObject, UIDocumentPickerDelegate, UIAdaptivePresentationControllerDelegate {
  private let channel: FlutterMethodChannel
  private var pendingResult: FlutterResult?
  private var activeScopedUrl: URL?

  init(messenger: FlutterBinaryMessenger) {
    channel = FlutterMethodChannel(
      name: "de.stageaudio.stagebook/files",
      binaryMessenger: messenger
    )
    super.init()
    channel.setMethodCallHandler { [weak self] call, result in
      self?.handle(call, result: result)
    }
  }

  deinit {
    releaseAccess()
  }

  private func releaseAccess() {
    if let url = activeScopedUrl {
      url.stopAccessingSecurityScopedResource()
      activeScopedUrl = nil
    }
  }

  private func handle(_ call: FlutterMethodCall, result: @escaping FlutterResult) {
    switch call.method {
    case "pickDirectory":
      DispatchQueue.main.async {
        guard let topVc = self.topViewController() else {
          result(nil)
          return
        }
        self.pendingResult = result
        let picker = UIDocumentPickerViewController(
          forOpeningContentTypes: [.folder],
          asCopy: false
        )
        picker.delegate = self
        picker.presentationController?.delegate = self
        picker.allowsMultipleSelection = false
        topVc.present(picker, animated: true)
      }
    case "releaseDirectoryAccess":
      releaseAccess()
      result(true)
    default:
      result(FlutterMethodNotImplemented)
    }
  }

  private func topViewController() -> UIViewController? {
    let scenes = UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }
    let window = scenes.flatMap { $0.windows }.first(where: { $0.isKeyWindow })
      ?? scenes.flatMap { $0.windows }.first
    var vc = window?.rootViewController
    while let presented = vc?.presentedViewController {
      vc = presented
    }
    return vc
  }

  func documentPicker(_ controller: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) {
    guard let res = pendingResult else { return }
    pendingResult = nil
    guard let url = urls.first else {
      res(nil)
      return
    }
    releaseAccess()
    _ = url.startAccessingSecurityScopedResource()
    activeScopedUrl = url
    res(url.path)
  }

  func documentPickerWasCancelled(_ controller: UIDocumentPickerViewController) {
    pendingResult?(nil)
    pendingResult = nil
  }

  func presentationControllerDidDismiss(_ presentationController: UIPresentationController) {
    pendingResult?(nil)
    pendingResult = nil
  }
}

/// Native iPadOS/iOS CoreMIDI + Bluetooth-MIDI (CME WIDI) bridge for StageBook.
/// Exposes:
/// - MethodChannel `de.stageaudio.stagebook/midi`
/// - EventChannel  `de.stageaudio.stagebook/midi_events`
final class StageBookIosMidiBridge: NSObject, FlutterStreamHandler {
  private let methodChannel: FlutterMethodChannel
  private let eventChannel: FlutterEventChannel

  private var eventSink: FlutterEventSink?
  private var midiClient = MIDIClientRef()
  private var inputPort = MIDIPortRef()
  private var outputPort = MIDIPortRef()
  private var isClientReady = false

  private var listening = false
  private var currentPortFilter: String = "*ALL*"
  private var connectedSources: [MIDIEndpointRef] = []
  private var sourceNamesByRefCon: [UnsafeMutableRawPointer: String] = [:]

  init(messenger: FlutterBinaryMessenger) {
    methodChannel = FlutterMethodChannel(
      name: "de.stageaudio.stagebook/midi",
      binaryMessenger: messenger
    )
    eventChannel = FlutterEventChannel(
      name: "de.stageaudio.stagebook/midi_events",
      binaryMessenger: messenger
    )
    super.init()

    eventChannel.setStreamHandler(self)
    methodChannel.setMethodCallHandler { [weak self] call, result in
      self?.handleMethodCall(call, result: result)
    }
    setupCoreMidi()
  }

  deinit {
    stopListening()
    if inputPort != 0 { MIDIPortDispose(inputPort) }
    if outputPort != 0 { MIDIPortDispose(outputPort) }
    if midiClient != 0 { MIDIClientDispose(midiClient) }
  }

  private func setupCoreMidi() {
    let status = MIDIClientCreateWithBlock("StageBookMIDIClient" as CFString, &midiClient) { [weak self] notifPtr in
      let msgId = notifPtr.pointee.messageID
      if msgId == .msgSetupChanged || msgId == .msgObjectAdded || msgId == .msgObjectRemoved {
        DispatchQueue.main.async {
          guard let self = self else { return }
          if self.listening {
            self.reconnectInputSources()
          }
          self.eventSink?(["kind": "ports_changed"])
        }
      }
    }
    guard status == noErr else { return }

    let outStatus = MIDIOutputPortCreate(midiClient, "StageBookOut" as CFString, &outputPort)
    guard outStatus == noErr else { return }

    if #available(iOS 14.0, *) {
      let inStatus = MIDIInputPortCreateWithProtocol(
        midiClient,
        "StageBookIn" as CFString,
        ._1_0,
        &inputPort
      ) { [weak self] eventListPtr, srcConnRefCon in
        self?.handleIncomingEventList(eventListPtr, srcConnRefCon: srcConnRefCon)
      }
      isClientReady = (inStatus == noErr)
    } else {
      isClientReady = true
    }
  }

  private func endpointDisplayName(_ endpoint: MIDIEndpointRef, fallback: String) -> String {
    var displayName: Unmanaged<CFString>?
    if MIDIObjectGetStringProperty(endpoint, kMIDIPropertyDisplayName, &displayName) == noErr,
       let str = displayName?.takeRetainedValue() as String?,
       !str.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty {
      return str.trimmingCharacters(in: .whitespacesAndNewlines)
    }
    var name: Unmanaged<CFString>?
    if MIDIObjectGetStringProperty(endpoint, kMIDIPropertyName, &name) == noErr,
       let str = name?.takeRetainedValue() as String?,
       !str.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty {
      return str.trimmingCharacters(in: .whitespacesAndNewlines)
    }
    return fallback
  }

  private func listSources() -> [(MIDIEndpointRef, String)] {
    let count = MIDIGetNumberOfSources()
    var result: [(MIDIEndpointRef, String)] = []
    for i in 0..<count {
      let ep = MIDIGetSource(i)
      if ep != 0 {
        result.append((ep, endpointDisplayName(ep, fallback: "MIDI In #\(i + 1)")))
      }
    }
    return result
  }

  private func listDestinations() -> [(MIDIEndpointRef, String)] {
    let count = MIDIGetNumberOfDestinations()
    var result: [(MIDIEndpointRef, String)] = []
    for i in 0..<count {
      let ep = MIDIGetDestination(i)
      if ep != 0 {
        result.append((ep, endpointDisplayName(ep, fallback: "MIDI Out #\(i + 1)")))
      }
    }
    return result
  }

  private func handleMethodCall(_ call: FlutterMethodCall, result: @escaping FlutterResult) {
    switch call.method {
    case "listInputPorts":
      result(listSources().map { $0.1 })

    case "listOutputPorts":
      result(listDestinations().map { $0.1 })

    case "startListening":
      let args = call.arguments as? [String: Any]
      currentPortFilter = (args?["portFilter"] as? String)?.trimmingCharacters(in: .whitespacesAndNewlines) ?? "*ALL*"
      listening = true
      let opened = reconnectInputSources()
      result(opened)

    case "stopListening":
      stopListening()
      result(true)

    case "sendMidiBytes":
      let args = call.arguments as? [String: Any]
      let portHint = (args?["portHint"] as? String)?.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
      let rawBytes = (args?["bytes"] as? [NSNumber])?.map { UInt8($0.intValue & 0xFF) } ?? []
      let sentPorts = sendMidi(bytes: rawBytes, portHint: portHint)
      result(["sentCount": sentPorts.count, "ports": sentPorts])

    case "openBluetoothMidiPicker":
      DispatchQueue.main.async {
        guard let topVc = self.topViewController() else {
          result(["opened": false, "message": "Kein aktives Fenster für Bluetooth-MIDI-Dialog gefunden."])
          return
        }
        let btVc = CABTMIDICentralViewController()
        let nav = UINavigationController(rootViewController: btVc)
        btVc.navigationItem.rightBarButtonItem = UIBarButtonItem(
          barButtonSystemItem: .done,
          target: self,
          action: #selector(self.dismissBluetoothPicker)
        )
        nav.modalPresentationStyle = .formSheet
        topVc.present(nav, animated: true) {
          result(["opened": true, "message": "Bluetooth-MIDI-Kopplung (CME WIDI) geöffnet."])
        }
      }

    default:
      result(FlutterMethodNotImplemented)
    }
  }

  @objc private func dismissBluetoothPicker() {
    topViewController()?.dismiss(animated: true)
  }

  private func topViewController() -> UIViewController? {
    let scenes = UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }
    let window = scenes.flatMap { $0.windows }.first(where: { $0.isKeyWindow })
      ?? scenes.flatMap { $0.windows }.first
    var vc = window?.rootViewController
    while let presented = vc?.presentedViewController {
      vc = presented
    }
    return vc
  }

  @discardableResult
  private func reconnectInputSources() -> [String] {
    for ep in connectedSources {
      MIDIPortDisconnectSource(inputPort, ep)
    }
    connectedSources.removeAll()
    sourceNamesByRefCon.removeAll()

    guard isClientReady, inputPort != 0 else { return [] }

    let filter = currentPortFilter
    let matchAll = filter.isEmpty || filter == "*ALL*"
    var opened: [String] = []

    for (idx, item) in listSources().enumerated() {
      let (ep, name) = item
      if !matchAll && name.lowercased() != filter.lowercased() {
        continue
      }
      let refPtr = UnsafeMutableRawPointer(bitPattern: idx + 1)!
      sourceNamesByRefCon[refPtr] = name
      if MIDIPortConnectSource(inputPort, ep, refPtr) == noErr {
        connectedSources.append(ep)
        opened.append(name)
      }
    }
    return opened
  }

  private func stopListening() {
    listening = false
    for ep in connectedSources {
      MIDIPortDisconnectSource(inputPort, ep)
    }
    connectedSources.removeAll()
    sourceNamesByRefCon.removeAll()
  }

  @available(iOS 14.0, *)
  private func handleIncomingEventList(
    _ eventListPtr: UnsafePointer<MIDIEventList>,
    srcConnRefCon: UnsafeMutableRawPointer?
  ) {
    let portName: String
    if let ref = srcConnRefCon, let mapped = sourceNamesByRefCon[ref] {
      portName = mapped
    } else {
      portName = ""
    }

    guard let packetOffset = MemoryLayout<MIDIEventList>.offset(of: \.packet) else { return }
    var packetPtr = UnsafeRawPointer(eventListPtr)
      .advanced(by: packetOffset)
      .assumingMemoryBound(to: MIDIEventPacket.self)

    let numPackets = Int(eventListPtr.pointee.numPackets)
    for _ in 0..<numPackets {
      let wordCount = min(Int(packetPtr.pointee.wordCount), 64)
      withUnsafePointer(to: packetPtr.pointee.words) { wordsTuplePtr in
        wordsTuplePtr.withMemoryRebound(to: UInt32.self, capacity: 64) { words in
          for i in 0..<wordCount {
            let word = words[i]
            let mt = (word >> 28) & 0x0F
            if mt == 0x2 {
              let status = Int((word >> 16) & 0xFF)
              let data1 = Int((word >> 8) & 0x7F)
              let data2 = Int(word & 0x7F)
              let msgType = status & 0xF0
              let channel = (status & 0x0F) + 1

              var typeName: String?
              var value = data2
              if msgType == 0xB0 {
                typeName = "controlChange"
              } else if msgType == 0x90 && data2 > 0 {
                typeName = "noteOn"
              } else if msgType == 0xC0 {
                typeName = "programChange"
                value = 127
              }

              if let typeName = typeName {
                let payload: [String: Any] = [
                  "kind": "midi",
                  "type": typeName,
                  "channel": channel,
                  "number": data1,
                  "value": value,
                  "portName": portName,
                ]
                DispatchQueue.main.async { [weak self] in
                  self?.eventSink?(payload)
                }
              }
            }
          }
        }
      }
      packetPtr = UnsafePointer(MIDIEventPacketNext(packetPtr))
    }
  }

  private func sendMidi(bytes: [UInt8], portHint: String) -> [String] {
    guard isClientReady, outputPort != 0, bytes.count >= 2 else { return [] }
    let destinations = listDestinations()
    if destinations.isEmpty { return [] }

    let hintLower = portHint.lowercased()
    let matchAll = hintLower.isEmpty || hintLower == "*all*"
    let matched = destinations.filter { (_, name) in
      matchAll || name.lowercased().contains(hintLower)
    }
    let targets = matched.isEmpty && matchAll ? destinations : matched
    if targets.isEmpty { return [] }

    let status = bytes[0]
    let d1 = bytes[1] & 0x7F
    let d2: UInt8 = bytes.count >= 3 ? (bytes[2] & 0x7F) : 0

    var sentNames: [String] = []
    if #available(iOS 14.0, *) {
      var eventList = MIDIEventList()
      let packet = MIDIEventListInit(&eventList, ._1_0)
      let umpWord: UInt32 = (0x2 << 28) | (UInt32(status) << 16) | (UInt32(d1) << 8) | UInt32(d2)
      var words: [UInt32] = [umpWord]
      MIDIEventListAdd(&eventList, MemoryLayout<MIDIEventList>.size, packet, 0, 1, &words)

      for (dest, name) in targets {
        if MIDISendEventList(outputPort, dest, &eventList) == noErr {
          sentNames.append(name)
        }
      }
    }
    return sentNames
  }

  // MARK: - FlutterStreamHandler

  func onListen(withArguments arguments: Any?, eventSink events: @escaping FlutterEventSink) -> FlutterError? {
    self.eventSink = events
    return nil
  }

  func onCancel(withArguments arguments: Any?) -> FlutterError? {
    self.eventSink = nil
    return nil
  }
}
