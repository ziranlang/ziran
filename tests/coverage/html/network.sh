# Runs a program with one network interface that goes away and comes back.
# Call it in a user and network namespace of its own: unshare -rn sh network.sh
set -e
ip link add probe0 type dummy
ip address add 192.0.2.1/24 dev probe0
ip link set probe0 up
"$@" &
program=$!
sleep 1
ip link set probe0 down
sleep 1
ip link set probe0 up
wait "$program"
