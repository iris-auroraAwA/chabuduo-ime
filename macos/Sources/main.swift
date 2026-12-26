import Cocoa
import InputMethodKit

// IMKServer 必须在整个进程生命周期内保持存活
let connectionName = (Bundle.main.infoDictionary?["InputMethodConnectionName"] as? String) ?? "ChabuduoIM_Connection"
let server = IMKServer(name: connectionName, bundleIdentifier: Bundle.main.bundleIdentifier)
NSApplication.shared.run()
