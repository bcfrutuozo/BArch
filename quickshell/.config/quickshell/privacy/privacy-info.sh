#!/usr/bin/env bash
# O que está usando microfone, câmera e tela agora (usado pelo PrivacyWidget), em JSON:
#   {"mic":["Firefox"],"cam":["zoom"],"screen":["Screen"]}
# - microfone: streams de captura de áudio ativos no PipeWire (ignora medidores de volume,
#   capturas do som do sistema, que não são o microfone, e a escuta do barch-voice, que tem o
#   próprio indicador na barra);
# - câmera: processos com /dev/video* aberto (navegadores e apps que não passam pelo PipeWire)
#   e câmeras do PipeWire em uso;
# - tela: compartilhamentos ativos pelo portal do Hyprland (xdg-desktop-portal-hyprland), com
#   os apps que recebem a imagem (pelos links do PipeWire).
# Depende de: pipewire (pw-dump), jq, psmisc (fuser).

IGNORE='pavucontrol|PulseAudio Volume Control|cava|easyeffects|quickshell|wireplumber|barch-voice|barch-player'

pw=$(timeout 3 pw-dump 2>/dev/null || echo '[]')

# processos com a câmera aberta (só os do seu usuário são visíveis, o que basta).
# fuser em vez de find em /proc/*/fd: o find aborta (SIGABRT) quando um processo some no
# meio da varredura, e isto roda a cada 3 s. Sem /dev/video* o glob fica literal e fuser
# só falha em silêncio.
cam_procs=$(
  { fuser /dev/video[0-9]* 2>/dev/null || true; } \
    | tr ' ' '\n' | grep -E '^[0-9]+$' | sort -u \
    | while read -r pid; do cat "/proc/$pid/comm" 2>/dev/null; done \
    | sort -u | jq -R -s 'split("\n") | map(select(length > 0))'
)

jq -c --arg ignore "$IGNORE" --argjson camprocs "${cam_procs:-[]}" '
  [ .[] | select(.type == "PipeWire:Interface:Node") | { id: .id, state: .info.state, p: (.info.props // {}) } ] as $n
  | [ .[] | select(.type == "PipeWire:Interface:Link") | .info
      | select((.state // "") == "active" or (.state // "") == "paused") | { o: ."output-node-id", i: ."input-node-id" } ] as $l
  | def name: (.p."application.name" // .p."application.process.binary" // .p."node.name" // "Unknown");
    # the apps reading from these source nodes (through the links), by name
    def readers($ids): [ $l[] | select(.o as $o | $ids | index($o)) | .i ] as $in
                       | [ $n[] | select(.id as $x | $in | index($x)) | name ] | unique;
    ( [ $n[] | select(.p."media.class" == "Video/Source" and .state == "running"
                      and ((.p."node.name" // "") | test("^(xdph-streaming|xdg-desktop-portal-hyprland)"))) | .id ] ) as $screens
  | ( [ $n[] | select(.p."media.class" == "Video/Source" and .state == "running"
                      and ((.p."device.api" // "") | test("v4l2|libcamera"))) | .id ] ) as $cams
  | {
      mic: ( [ $n[]
             | select(.p."media.class" == "Stream/Input/Audio" and .state == "running")
             | select((.p."stream.capture.sink" // false) != true and (.p."stream.monitor" // false) != true)
             | name ]
           | map(select(test($ignore; "i") | not)) | unique ),
      # /dev/video* holders, plus whoever reads a PipeWire camera ("Camera" when the reader has no name)
      cam: ( ( ($camprocs | map(select(test("^(pipewire|wireplumber)$") | not)))
             + ( if ($cams | length) > 0 then (readers($cams) | if length > 0 then . else ["Camera"] end) else [] end ) )
           | unique ),
      # xdg-desktop-portal-hyprland casting a screen or a window (its node was "xdph-streaming-*", now
      # "xdg-desktop-portal-hyprland"): the apps receiving it, "Screen" when none is linked yet
      screen: ( if ($screens | length) > 0 then (readers($screens) | if length > 0 then . else ["Screen"] end) else [] end )
    }
' <<<"$pw" 2>/dev/null || echo '{"mic":[],"cam":[],"screen":[]}'
