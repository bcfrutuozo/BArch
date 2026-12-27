//@ pragma UseQApplication

// Barra em "ilhas" flutuantes: workspaces + janela ativa | relógio | tray + widgets + notificações + energia.
// As notificações são do próprio Quickshell (pasta notifications/), sem swaync.
// Proteção do OLED: ícones em contorno e pixel shift (as ilhas andam 1 px físico a cada 20 s).
// Cores, fontes e tamanhos vêm de theme/Theme.qml; os widgets leem de lá sozinhos.

pragma ComponentBehavior: Bound
import Quickshell
import Quickshell.Hyprland
import Quickshell.Services.SystemTray
import Quickshell.Services.Pipewire
import Quickshell.Widgets
import Quickshell.Io
import QtQuick
import QtQuick.Layouts
import QtQuick.Effects
import Quickshell.Wayland
import "theme"
import "screens"
import "control"
import "bluetooth"
import "pods"
import "gamepad"
import "mouse"
import "iphone"
import "network"
import "sysmon"
import "clipboard"
import "audio"
import "disks"
import "media"
import "vms"
import "tray"
import "updates"
import "ups"
import "health"
import "claude"
import "inbox"
import "launcher"
import "keys"
import "switcher"
import "overview"
import "agenda"
import "record"
import "minimize"
import "pin"
import "session"
import "peek"
import "notes"
import "privacy"
import "notifications"
import "replay"
import "weather"
import "vpn"
import "anon"
import "wallpaper"
import "polkit"
import "voice"
import "wow"

ShellRoot {
  id: shell

  SystemClock { id: clock; precision: SystemClock.Minutes }

  // Launcher de apps (Super): qs ipc call launcher toggle
  Launcher {}
  Keybinds {}
  Switcher {}
  Overview {}
  QuickNotes {}
  // Super tapped twice: the bar in front of everything, with the focus (barch peek)
  Peek { id: peek; barScreens: bars.names; barHeight: Theme.islandHeight + Theme.gap }
  // restaurar a sessão: o singleton só existe se alguém o usar, então é "tocado" aqui
  readonly property bool sessionReady: Session.ready
  SessionAsk {}

  // Balões de notificação (servidor próprio, no lugar do swaync)
  NotificationPopups {}
  // Papel de parede (no lugar do hyprpaper) e agente polkit (no lugar do hyprpolkitagent)
  Wallpaper {}
  PolkitDialog {}
  VoiceConfirm {}
  // Volume / mute on screen when it changes (media keys), so the eyes need not go up to the bar
  VolumeOsd { id: volumeOsd }
  // After a boss fight in World of Warcraft: what to do better, on the side monitor
  WowPanel {}

  // ---- OLED: pixel shift ----
  // As ilhas percorrem uma grade de 25×13 pixels físicos em zigue-zague,
  // 1 pixel físico a cada 20 s (imperceptível), indo e voltando a cada ~3,6 h.
  QtObject {
    id: oled
    readonly property int rangeX: 12        // px físicos para cada lado
    readonly property int rangeY: 12        // px físicos, só para cima
    readonly property real dpr: 2           // escala do monitor no Hyprland
    readonly property int stepSeconds: 20
    property int tick: 0

    readonly property int cols: rangeX * 2 + 1
    readonly property int rows: rangeY + 1
    readonly property int cells: cols * rows
    readonly property int idx: {
      const period = 2 * cells - 2
      const t = tick % period
      return t < cells ? t : period - t
    }
    readonly property int row: Math.floor(idx / cols)
    readonly property int col: idx % cols
    readonly property real shiftX: ((row % 2 === 0 ? col : cols - 1 - col) - rangeX) / dpr
    readonly property real shiftY: -row / dpr
  }

  Timer {
    interval: oled.stepSeconds * 1000
    running: true
    repeat: true
    onTriggered: oled.tick++
  }

  // ---- Ilha: retângulo de cantos justos (Theme.islandRadius) que cresce conforme o conteúdo ----
  component Island: Rectangle {
    default property alias content: row.data
    property int padding: 14
    property alias spacing: row.spacing

    implicitHeight: Theme.islandHeight
    implicitWidth: row.implicitWidth + padding * 2
    radius: Theme.islandRadius
    color: Theme.base
    border.color: Theme.surface
    border.width: 1

    Behavior on implicitWidth { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

    // Clique na ilha inteira (fica atrás do conteúdo; só ativa com clickable: true)
    id: island
    property bool clickable: false
    signal clicked()
    MouseArea {
      anchors.fill: parent
      enabled: island.clickable
      onClicked: island.clicked()
    }

    RowLayout {
      id: row
      anchors.centerIn: parent
      spacing: 10
    }
  }

  component Label: Text {
    color: Theme.text
    font.family: Theme.font
    font.pixelSize: Theme.fontSize
  }

  Variants {
    id: bars
    // Barra só no monitor principal; se ele estiver desconectado, volta a aparecer em todos.
    // O model são nomes (Screens.names), não os objetos de Quickshell.screens: a lista direta
    // muda no meio da criação das janelas (boot, resume, hotplug) e derruba o quickshell
    // (ver screens/Screens.qml).
    // Nunca ler bars.model de dentro do delegate: o getter copia a lista enquanto o laço de
    // criação do quickshell 0.3.2 ainda itera nela com iteradores não-const (detach), e a
    // iteração seguinte lê lixo e derruba a barra (SIGSEGV em Variants::updateVariants toda
    // vez que o monitor dormia, 2026-10-30). Por isso a lista fica numa propriedade própria.
    readonly property var names: Screens.names.includes("DP-1") ? ["DP-1"] : Screens.names
    model: names

    PanelWindow {
      id: bar
      required property string modelData       // nome do monitor
      // só a primeira barra responde ao IPC dos widgets que existem uma vez por barra
      readonly property bool primary: modelData === bars.names[0]
      screen: Screens.byName(modelData)
      anchors { top: true; left: true; right: true }
      implicitHeight: Theme.islandHeight + Theme.gap
      color: "transparent"

      // Overlay shows over fullscreen windows (peek/Peek.qml). Under one the bar gets no frames, so it would never
      // commit the new layer: there the surface is mapped again, already in it. Going back needs no such thing.
      WlrLayershell.layer: WlrLayer.Top
      Connections {
        target: peek
        function onShownChanged() {
          const ws = Hyprland.monitorFor(bar.screen)?.activeWorkspace
          const covered = peek.shown && ws && ws.hasFullscreen
          if (!peek.shown && Popups.current) Popups.current.visible = false
          if (covered) bar.visible = false
          bar.WlrLayershell.layer = peek.shown ? WlrLayer.Overlay : WlrLayer.Top
          if (covered) bar.visible = true
        }
      }

      // Libera o teclado só enquanto há senha de Wi-Fi, busca no clipboard, filtro de região da VPN ou de idioma da voz para digitar
      WlrLayershell.keyboardFocus: (wifi.wantsKeyboard || clip.wantsKeyboard || control.wantsKeyboard || voice.wantsKeyboard || calendar.wantsKeyboard) ? WlrKeyboardFocus.OnDemand : WlrKeyboardFocus.None

      // ---- room for each island: none grows into another ----
      // The left keeps the workspaces and 80 px of title, the clock island keeps time, date and weather (the
      // song's title takes what is left), and the right island (tray included) gets the rest; past that the
      // row scrolls (tray/ArrangeRow.qml).
      readonly property real leftMinWidth: wsIsland.width
          + (titleIsland.visible ? leftRow.spacing + titleIsland.padding * 2 + 80 : 0)
      readonly property real clockFixedWidth: clockIsland.padding * 2 + clockTime.implicitWidth
          + 4 + clockDate.implicitWidth + clockIsland.spacing * 2
          + (weather.visible ? clockIsland.spacing + weather.implicitWidth : 0)
          + (privacy.visible ? clockIsland.spacing + privacy.implicitWidth : 0)
          + (media.visible ? clockIsland.spacing + media.chromeWidth : 0)
      readonly property real rightMaxWidth: width - Theme.gap * 4 - leftMinWidth - clockFixedWidth

      // ================= ESQUERDA: workspaces + janela ativa =================
      Row {
        id: leftRow
        anchors.left: parent.left
        anchors.leftMargin: Theme.gap
        anchors.bottom: parent.bottom
        spacing: 8
        transform: Translate { x: oled.shiftX; y: oled.shiftY }

        Island {
          id: wsIsland
          padding: 6
          spacing: 5

          // apps abertos em cada workspace: id → [classes] (sem repetir), para os ícones
          property var apps: ({})
          function iconFor(cls) { return AppIcons.of(cls || "") }
          Process {
            id: wsAppsProc
            command: ["hyprctl", "clients", "-j"]
            running: true
            stdout: StdioCollector {
              onStreamFinished: {
                let list = []
                try { list = JSON.parse(text) } catch (e) { return }
                const m = {}
                for (const c of list) {
                  if (!c.workspace || !(c.workspace.id > 0) || !c.class) continue   // specials have no id
                  const k = c.workspace.id
                  if (!m[k]) m[k] = []
                  if (!m[k].includes(c.class)) m[k].push(c.class)
                }
                wsIsland.apps = m
              }
            }
          }
          Timer { id: wsAppsLater; interval: 120; onTriggered: wsAppsProc.running = true }
          Connections {
            target: Hyprland
            function onRawEvent(event) {
              const n = event.name
              if (n === "openwindow" || n === "closewindow" || n === "movewindow" || n === "movewindowv2"
                  || n === "windowtitle" || n === "createworkspace" || n === "destroyworkspace")
                wsAppsLater.restart()
            }
          }

          Repeater {
            model: Hyprland.workspaces

            Rectangle {
              id: ws
              required property var modelData
              readonly property var classes: wsIsland.apps[modelData.id] || []
              readonly property int maxIcons: 4
              visible: modelData.id > 0          // esconde workspaces especiais
              implicitHeight: 20
              implicitWidth: Math.max(modelData.focused ? 38 : 20, wsRow.implicitWidth + 14)
              radius: 4
              // workspace ativo em contorno (a pílula preenchida era o maior bloco fixo da barra)
              color: wsMouse.containsMouse ? Theme.surface : "transparent"
              border.width: modelData.focused ? 1.5 : 0
              border.color: Theme.accent

              Behavior on implicitWidth { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
              Behavior on color { ColorAnimation { duration: 150 } }

              Row {
                id: wsRow
                anchors.centerIn: parent
                spacing: 4

                Label {
                  anchors.verticalCenter: parent.verticalCenter
                  text: ws.modelData.name
                  color: ws.modelData.focused ? Theme.accent : Theme.subtext
                  font.pixelSize: 11
                  font.bold: ws.modelData.focused
                }
                // ícones dos apps abertos neste workspace (até 4, depois "+n")
                Repeater {
                  model: ws.classes.slice(0, ws.maxIcons)
                  IconImage {
                    required property var modelData
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined   // null while the Repeater creates or drops it
                    implicitSize: 13
                    source: wsIsland.iconFor(modelData)
                    opacity: ws.modelData.focused ? 1 : 0.6
                  }
                }
                Label {
                  visible: ws.classes.length > ws.maxIcons
                  anchors.verticalCenter: parent.verticalCenter
                  text: "+" + (ws.classes.length - ws.maxIcons)
                  color: Theme.subtext
                  font.pixelSize: 10
                }
              }

              MouseArea {
                id: wsMouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: Hyprland.dispatch('hl.dsp.focus({ workspace = "' + ws.modelData.name + '" })')
              }
            }
          }

          // Rolar o mouse sobre a ilha troca de workspace
          WheelHandler {
            onWheel: event => Hyprland.dispatch('hl.dsp.focus({ workspace = "' + (event.angleDelta.y > 0 ? "e-1" : "e+1") + '" })')
          }
        }

        Island {
          id: titleIsland
          property string title: ""
          visible: title !== ""        // sem janela focada, a ilha some

          // Pergunta o título ao Hyprland sempre que o foco ou o título muda
          Process {
            id: titleProc
            command: ["hyprctl", "activewindow", "-j"]
            running: true
            stdout: StdioCollector {
              onStreamFinished: {
                try { titleIsland.title = JSON.parse(text).title || "" }
                catch (e) { titleIsland.title = "" }
              }
            }
          }
          Connections {
            target: Hyprland
            function onRawEvent(event) {
              const n = event.name
              if (n === "activewindow" || n === "windowtitle" || n === "closewindow" || n === "workspace")
                titleProc.running = true
            }
          }

          Label {
            text: titleIsland.title
            color: Theme.subtext
            elide: Text.ElideRight
            // never reaches the clock: what is left between the workspaces and the clock island
            Layout.maximumWidth: Math.max(80, Math.min(420, clockIsland.x - Theme.gap - leftRow.x - wsIsland.width - leftRow.spacing - titleIsland.padding * 2))
          }
        }
      }

      // ================= CENTRO: relógio =================
      Island {
        id: clockIsland
        // centered, but slides left when the right island grows into it (it used to sit on top)
        // never over the left islands either: at least the workspaces and a bit of the title stay visible
        x: Math.max(leftRow.x + bar.leftMinWidth + Theme.gap,
                    Math.min((parent.width - width) / 2, rightIsland.x - Theme.gap - width))
        anchors.bottom: parent.bottom
        transform: Translate { x: oled.shiftX; y: oled.shiftY }

        // Clique abre/fecha o calendário
        clickable: true
        onClicked: Popups.toggle(calendar)

        // Microphone, camera or screen in use by an app (yellow, green, red): left of the time, only while it
        // lasts. barch-voice's listening and dictation are left out: they have their own indicator.
        PrivacyWidget { id: privacy; frame: bar.primary }   // and the red frame around the screens while one is shared

        Label {
          id: clockTime
          text: Qt.formatDateTime(clock.date, "HH:mm")
          font.bold: true
          font.pixelSize: Theme.fontSize + 1
        }
        Rectangle { implicitWidth: 4; implicitHeight: 4; radius: 2; color: Theme.accent }
        Label {
          id: clockDate
          text: clock.date.toLocaleString(Qt.locale("en_US"), "ddd dd MMM")
          color: Theme.subtext
        }

        // Clima (Open-Meteo): ícone + temperatura; clique abre a previsão
        WeatherWidget { id: weather; city: "Tatuí"; country: "BR" }

        // Música (aparece só quando algo está tocando ou pausado)
        // its title takes only the room between the left islands and the right one
        MediaWidget {
          id: media
          iphone: iphoneItem
          maxTitleWidth: Math.max(0, Math.min(260, rightIsland.x - Theme.gap - (leftRow.x + bar.leftMinWidth + Theme.gap)
                                                   - bar.clockFixedWidth))
        }
      }

      // ---- Calendário e agenda ----
      CalendarPopup { id: calendar; anchorItem: clockIsland; sysClock: clock }

      // Fecha o calendário ao clicar fora dele
      HyprlandFocusGrab {
        windows: [calendar]
        active: calendar.visible
        onCleared: Popups.hide(calendar)
      }

      // ================= DIREITA: tray + AirPods + notificações + energia =================
      Island {
        id: rightIsland
        border.color: rightRest.arranging ? Theme.accent : Theme.surface
        anchors.right: parent.right
        anchors.rightMargin: Theme.gap
        anchors.bottom: parent.bottom
        transform: Translate { x: oled.shiftX; y: oled.shiftY }
        spacing: 12

        // Tray apps and the bar's widgets in one row, in the order kept in ~/.local/state/quickshell/tray-order.json:
        // right-click the power button to arrange it (drag the icons), or `barch tray` (tray/ArrangeRow.qml).
        // Every child with an objectName is placed by the row; the power button stays last, outside it.
        ArrangeRow {
          id: rightRest
          ipcEnabled: bar.primary
          maxWidth: Math.max(28, bar.rightMaxWidth - rightIsland.padding * 2 - rightIsland.spacing - powerBtn.implicitWidth)

          Repeater {
            model: SystemTray.items
            TrayIcon { window: bar }
          }

          // o BArch Player tocando sem janela (media/PlayerTray.qml): some quando a janela está aberta
          PlayerTray { objectName: "player" }

          // Monitor de recursos
          PinWidget { objectName: "pin" }
          MinimizedWidget { objectName: "minimized" }
          RecordWidget { objectName: "record" }
          MicRecordWidget { objectName: "mic-record" }
          ReplayWidget { objectName: "replay" }
          SysMonitor { objectName: "sysmon" }

          // Discos
          DiskWidget { objectName: "disks" }

          // Máquinas virtuais
          VmWidget { objectName: "vms"; hideWhenEmpty: true }     // only once a VM is defined (virt-manager)

          // AirPods (some sozinho quando não há fones)
          AirPodsWidget { objectName: "airpods" }

          // Bluetooth gamepads (Xbox controller): only while one is connected
          GamepadWidget { objectName: "gamepad" }

          // the Corsair Scimitar's battery (agent/mouse.py): only while the mouse answers
          MouseWidget { objectName: "mouse" }
          // the iPhone (BlueFerry): battery and what is connected, only while it is around
          IPhoneWidget { id: iphoneItem; objectName: "iphone"; others: phonesItem }
          // any other phone, an icon each, and which one plays on this PC
          OtherPhones { id: phonesItem; objectName: "phones"; iphone: iphoneItem }
          // the UPS (agent/ups.py): charge, on mains or on battery, asks for a new battery
          UpsWidget { objectName: "ups" }

          // Volume (while it is in use the on-screen pill stays out: the eyes are already here)
          VolumeWidget { objectName: "volume"; onBusyChanged: volumeOsd.quiet = busy }

          // Histórico da área de transferência
          ClipboardWidget { id: clip; objectName: "clipboard" }

          // Rede: cabo e Wi-Fi em botões separados
          WiredWidget { objectName: "wired" }
          WifiWidget { id: wifi; objectName: "wifi" }

          // VPN (PIA): só aparece com o túnel ligado
          VpnWidget { objectName: "vpn" }

          // Voz (barch-voice: Super+B comandos, Super+D ditado): só aparece com o serviço ligado
          VoiceWidget { id: voice; objectName: "voice" }

          // Bluetooth
          BluetoothWidget { objectName: "bluetooth" }

          // Notificações (central + não perturbe)
          NotificationCenter { objectName: "notifications" }

          // O que espera uma decisão do Bruno (review de música e vídeo, livros, falhas, saúde, agentes)
          InboxWidget { objectName: "inbox"; ipcEnabled: bar.primary }

          // Uso do plano do Claude (sessão de 5 h na barra; semana, Fable, plano e agentes no painel)
          ClaudeUsage { objectName: "claude"; ipcEnabled: bar.primary }

          // Atualizações
          HealthWidget { objectName: "health"; ipcEnabled: bar.primary }
          UpdatesWidget {
            objectName: "updates"
            scheduled: bar.primary
            kernelScript: "/home/bcfrutuozo/.local/bin/kernel-update"
          }

          // Central de controle: modo claro/escuro, cafeína, luz noturna, não perturbe, captura
          ControlCenter { id: control; objectName: "control"; window: bar; ipcEnabled: bar.primary }

        }

        // Energia
        Label {
          id: powerBtn
          text: "\uDB81\uDC25"   // nf-md-power
          color: powerMenu.visible ? Theme.red
               : powerMouse.containsMouse ? Theme.accent : Theme.text
          font.pixelSize: Theme.fontSize + 2
          Behavior on color { ColorAnimation { duration: 150 } }

          MouseArea {
            id: powerMouse
            anchors.fill: parent
            anchors.margins: -4
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            // right click: arrange the island's icons (drag them; right-click again to finish)
            onClicked: m => m.button === Qt.RightButton ? rightRest.setArranging(!rightRest.arranging) : Popups.toggle(powerMenu)
          }
        }
      }

      // ---- Menu de energia ----
      PowerMenu { id: powerMenu; anchorItem: rightIsland }

      // Fecha o menu de energia ao clicar fora dele
      HyprlandFocusGrab {
        windows: [powerMenu]
        active: powerMenu.visible
        onCleared: Popups.hide(powerMenu)
      }
    }
  }
}
