# Polls the machine twice a second and writes one line per poll (time, status fields, log state, latest alert id).
# Usage: bash tools/watch_machine.sh <outfile.csv> [seconds] <machine address>   (find it with arp -a)
OUT="$1"; END=$(( $(date +%s) + ${2:-600} )); IP="${3:-${MACHINE_IP:?give the machine address as the third argument}}"
echo "time,state,brew,pump,bar,scaleG,weightG,src,shotS,logOn,logging,pumpedG,predictedG,lastAlert" > "$OUT"
while [ $(date +%s) -lt $END ]; do
  s=$(curl -s -m 2 http://$IP/api/status); f=$(curl -s -m 2 http://$IP/api/flowtest); a=$(curl -s -m 2 http://$IP/api/alerts)
  g() { echo "$1" | grep -o "\"$2\":[^,}]*" | head -1 | cut -d: -f2 | tr -d '"'; }
  [ -z "$s" ] && { echo "$(date +%T.%N | cut -c1-12),NO ANSWER" >> "$OUT"; sleep 0.5; continue; }
  echo "$(date +%T.%N | cut -c1-12),$(g "$s" shotState),$(g "$s" brewSwitchOn),$(g "$s" pumpPower),$(g "$s" pressureBar),$(g "$f" scaleG),$(g "$s" weightG),$(g "$s" scaleSource),$(g "$s" shotSeconds),$(echo "$f" | grep -o '"log":{"on":[a-z]*' | cut -d: -f3),$(echo "$f" | grep -o '"logging":[a-z]*' | cut -d: -f2),$(g "$f" pumpedG),$(g "$f" predictedG),$(g "$a" lastId)" >> "$OUT"
  sleep 0.4
done
