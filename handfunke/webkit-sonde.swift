// WebKit-Sonde (2026-12-07): laedt eine Seite in WKWebView -- dieselbe
// Engine wie Safari --, offscreen und ohne den Bildschirm zu nehmen, fuehrt
// Schritte aus einer JS-Datei aus und schreibt ein PNG. Damit ist „in
// Safari nicht geprueft" kein Dauerzustand mehr. Gefahren von
// pruefe-webkit.sh.
//   sonde URL BREITE HOEHE SCHRITTE.js AUS.png
// SCHRITTE.js ist der Rumpf einer async-Funktion; ihr Rueckgabewert
// (String) wird ausgegeben. Gibt er "neu geladen" zurueck, laeuft er nach
// dem naechsten Laden noch einmal.
//
// Falle: ein Fenster ausserhalb des Schirms gilt WebKit als verdeckt, die
// Seite als `hidden`, und requestAnimationFrame steht still -- Panadapter
// und Wasserfall blieben schwarz, ohne einen einzigen Fehler. Darum wird
// die Verdeckungs-Erkennung der WebView abgeschaltet (privat, aber nur im
// Pruefstand).
import AppKit
import WebKit

let a = CommandLine.arguments
guard a.count >= 6 else { print("sonde URL BREITE HOEHE SCHRITTE.js AUS.png"); exit(2) }
let url = URL(string: a[1])!
let breite = Double(a[2])!, hoehe = Double(a[3])!
let schritte = try! String(contentsOfFile: a[4], encoding: .utf8)
let aus = a[5]

let app = NSApplication.shared
app.setActivationPolicy(.prohibited)

final class Fuehrer: NSObject, WKNavigationDelegate, WKUIDelegate {
  let web: WKWebView
  let fenster: NSWindow
  var gestartet = false
  init(_ rahmen: NSRect) {
    let k = WKWebViewConfiguration()
    k.mediaTypesRequiringUserActionForPlayback = []
    k.websiteDataStore = .nonPersistent()
    let fang = """
    window.__fehler = [];
    addEventListener('error', e => __fehler.push('E ' + e.message + ' @' + (e.filename||'').split('/').pop() + ':' + e.lineno));
    addEventListener('unhandledrejection', e => __fehler.push('R ' + (e.reason && (e.reason.stack || e.reason.message) || e.reason)));
    const ce = console.error; console.error = (...a) => { __fehler.push('C ' + a.join(' ')); ce(...a); };
    """
    k.userContentController.addUserScript(WKUserScript(source: fang, injectionTime: .atDocumentStart, forMainFrameOnly: true))
    web = WKWebView(frame: rahmen, configuration: k)
    fenster = NSWindow(contentRect: NSRect(x: -20000, y: -20000, width: rahmen.width, height: rahmen.height),
                       styleMask: [.borderless], backing: .buffered, defer: false)
    super.init()
    for n in ["_setWindowOcclusionDetectionEnabled:", "_setPageVisibilityOverrideEnabled:"] {
      let sel = NSSelectorFromString(n)
      FileHandle.standardError.write("\(n) \(web.responds(to: sel))\n".data(using: .utf8)!)
      if web.responds(to: sel) {
        typealias F = @convention(c) (AnyObject, Selector, Bool) -> Void
        let imp = web.method(for: sel)
        unsafeBitCast(imp, to: F.self)(web, sel, n.contains("Occlusion") ? false : true)
      }
    }
    fenster.contentView = web
    fenster.setFrameOrigin(NSPoint(x: -20000, y: -20000))
    fenster.orderBack(nil)
    web.navigationDelegate = self
    web.uiDelegate = self
  }
  func webView(_ w: WKWebView, didFinish n: WKNavigation!) {
    w.callAsyncJavaScript(schritte, arguments: [:], in: nil, in: .page) { erg in
      switch erg {
      case .success(let v):
        let t = v as? String ?? String(describing: v)
        if t == "neu geladen" { return }
        print(t)
      case .failure(let f): print("JS-FEHLER: \(f)")
      }
      let c = WKSnapshotConfiguration()
      w.takeSnapshot(with: c) { bild, _ in
        if let b = bild, let t = b.tiffRepresentation, let r = NSBitmapImageRep(data: t),
           let png = r.representation(using: .png, properties: [:]) {
          try? png.write(to: URL(fileURLWithPath: aus))
        }
        exit(0)
      }
    }
  }
  func webView(_ w: WKWebView, didFail n: WKNavigation!, withError e: Error) { print("LADEFEHLER \(e)"); exit(1) }
  func webView(_ w: WKWebView, didFailProvisionalNavigation n: WKNavigation!, withError e: Error) { print("LADEFEHLER \(e)"); exit(1) }
}

let f = Fuehrer(NSRect(x: 0, y: 0, width: breite, height: hoehe))
f.web.load(URLRequest(url: url))
DispatchQueue.main.asyncAfter(deadline: .now() + 240) { print("ZEITUEBERSCHREITUNG"); exit(3) }
app.run()
