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
import "network"
import "sysmon"
import "clipboard"
import "audio"
import "disks"
import "media"
import "vms"
import "updates"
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
import "corner"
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

ShellRoot {
  id: shell

  SystemClock { id: clock; precision: SystemClock.Minutes }

  // Launcher de apps (Super): qs ipc call launcher toggle
  Launcher {}
  Keybinds {}
  Switcher {}
  Overview {}
  HotCorner {}
  QuickNotes {}
  // restaurar a sessão: o singleton só existe se alguém o usar, então é "tocado" aqui
  readonly property bool sessionReady: Session.ready

  // Balões de notificação (servidor próprio, no lugar do swaync)
  NotificationPopups {}
  // Papel de parede (no lugar do hyprpaper) e agente polkit (no lugar do hyprpolkitagent)
  Wallpaper {}
  PolkitDialog {}
  // Volume / mute on screen when it changes (media keys), so the eyes need not go up to the bar
  VolumeOsd { id: volumeOsd }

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

      // Libera o teclado só enquanto há senha de Wi-Fi, busca no clipboard, filtro de região da VPN ou de idioma da voz para digitar
      WlrLayershell.keyboardFocus: (wifi.wantsKeyboard || clip.wantsKeyboard || control.wantsKeyboard || voice.wantsKeyboard) ? WlrKeyboardFocus.OnDemand : WlrKeyboardFocus.None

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
          function iconFor(cls) {
            const e = DesktopEntries.heuristicLookup ? DesktopEntries.heuristicLookup(cls) : null
            return Quickshell.iconPath(e && e.icon ? e.icon : (cls || "").toLowerCase(), "application-x-executable")
          }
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
        x: Math.max(Theme.gap, Math.min((parent.width - width) / 2, rightIsland.x - Theme.gap - width))
        anchors.bottom: parent.bottom
        transform: Translate { x: oled.shiftX; y: oled.shiftY }

        // Clique abre/fecha o calendário
        clickable: true
        onClicked: Popups.toggle(calendar)

        Label {
          text: Qt.formatDateTime(clock.date, "HH:mm")
          font.bold: true
          font.pixelSize: Theme.fontSize + 1
        }
        Rectangle { implicitWidth: 4; implicitHeight: 4; radius: 2; color: Theme.accent }
        Label {
          text: clock.date.toLocaleString(Qt.locale("en_US"), "ddd dd MMM")
          color: Theme.subtext
        }

        // Clima (Open-Meteo): ícone + temperatura; clique abre a previsão
        WeatherWidget { city: "Tatuí"; country: "BR" }

        // Música (aparece só quando algo está tocando ou pausado)
        MediaWidget {}
      }

      // ---- Calendário (somente consulta) ----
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
        anchors.right: parent.right
        anchors.rightMargin: Theme.gap
        anchors.bottom: parent.bottom
        transform: Translate { x: oled.shiftX; y: oled.shiftY }
        spacing: 12

        // Tray
        Repeater {
          model: SystemTray.items

          IconImage {
            id: trayIcon
            required property var modelData
            // no modo claro, troca ícones de painel claros pela versão escura do tema (Theme.trayIcon)
            source: Theme.trayIcon(modelData.icon)
            implicitSize: 16
            // apps que escolhem a cor do ícone por conta própria (e erram o contraste com a barra):
            // o ícone vira uma silhueta na cor do texto da barra, em qualquer modo
            readonly property bool forceMono: Theme.monoTrayApps.some(a =>
                ((modelData.id || "") + " " + (modelData.title || "")).toLowerCase().includes(a))
            layer.enabled: forceMono
            layer.effect: MultiEffect {
              brightness: Theme.isDark ? 1.0 : -1.0     // vira branco no escuro, preto no claro
              colorization: 1.0
              colorizationColor: Theme.fg
            }
            scale: trayMouse.containsMouse ? 1.2 : 1.0
            Behavior on scale { NumberAnimation { duration: 120 } }

            QsMenuAnchor {
              id: menuAnchor
              menu: trayIcon.modelData.menu
              anchor.window: bar
            }

            MouseArea {
              id: trayMouse
              anchors.fill: parent
              hoverEnabled: true
              acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
              onClicked: mouse => {
                const item = trayIcon.modelData
                if (mouse.button === Qt.RightButton || item.onlyMenu) {
                  if (item.hasMenu) {
                    // abre logo abaixo do ícone
                    const pos = trayIcon.mapToItem(null, 0, trayIcon.height)
                    menuAnchor.anchor.rect.x = pos.x
                    menuAnchor.anchor.rect.y = pos.y
                    menuAnchor.open()
                  } else {
                    // Apps Wine/Proton: pede o menu direto ao app, na posição do cursor
                    Quickshell.execDetached(["bash", Quickshell.shellDir + "/sni-context-menu.sh", item.id])
                  }
                } else if (mouse.button === Qt.MiddleButton) {
                  item.secondaryActivate()
                } else {
                  item.activate()
                }
              }
            }
          }
        }

        // o BArch Player tocando sem janela (media/PlayerTray.qml): some quando a janela está aberta
        PlayerTray {}

        // Monitor de recursos
        PrivacyWidget {}
        PinWidget {}
        MinimizedWidget {}
        RecordWidget {}
        MicRecordWidget {}
        ReplayWidget {}
        SysMonitor {}

        // Discos
        DiskWidget {}

        // Máquinas virtuais
        VmWidget {}

        // AirPods (some sozinho quando não há fones)
        AirPodsWidget {}

        // Bluetooth gamepads (Xbox controller): only while one is connected
        GamepadWidget {}

        // the Corsair Scimitar's battery (agent/mouse.py): only while the mouse answers
        MouseWidget {}

        // Volume (while it is in use the on-screen pill stays out: the eyes are already here)
        VolumeWidget { onBusyChanged: volumeOsd.quiet = busy }

        // Histórico da área de transferência
        ClipboardWidget { id: clip }

        // Rede: cabo e Wi-Fi em botões separados
        WiredWidget {}
        WifiWidget { id: wifi }

        // VPN (PIA): só aparece com o túnel ligado
        VpnWidget {}

        // Controle por voz (barch-voice): só aparece com o serviço ligado
        VoiceWidget { id: voice }

        // Bluetooth
        BluetoothWidget {}

        // Notificações (central + não perturbe)
        NotificationCenter {}

        // O que espera uma decisão do Bruno (review de música e vídeo, livros, falhas, saúde, agentes)
        InboxWidget { ipcEnabled: bar.primary }

        // Uso do plano do Claude (sessão de 5 h na barra; semana, Fable, plano e agentes no painel)
        ClaudeUsage { ipcEnabled: bar.primary }

        // Atualizações
        HealthWidget { ipcEnabled: bar.primary }
        UpdatesWidget {
          kernelScript: "/home/bcfrutuozo/.local/bin/kernel-update"
        }

        // Central de controle: modo claro/escuro, cafeína, luz noturna, não perturbe, captura
        ControlCenter { id: control; window: bar; ipcEnabled: bar.primary }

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
            onClicked: Popups.toggle(powerMenu)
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
