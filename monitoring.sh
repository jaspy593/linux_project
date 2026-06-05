#!/bin/bash

#recuperation CPU, Memoire et Disk
nombre_cpu=$(nproc)
cpu_utiliser=$(top -bn 1 | grep "Cpu(s)" | awk '{print $2 + $4}')
memoire_utiliser=$(free -m | grep Mem| awk '{print $3}')
memoire_libre=$(free -m | grep Mem | awk '{print $4}')
cache=$(free -m | grep Mem | awk '{print $6}')
echange=$(free -m | grep Échange| awk '{print $3}')
disk_utiliser=$(df -h / | tail -1 | awk '{print $3}')
disk_utiliser_pourcent=$(df -h / | tail -1 | awk '{print $5+0}')
total_disk=$(df -h / | tail -1 | awk '{print $2}')
disk_libre=$(df -h / | tail -1 | awk '{print $4}')
charge=$(cat /proc/loadavg | awk '{print $1}')
actif=$(cat /proc/loadavg | awk '{print $4}')
#Calcul
cpu_libre=$((100 - cpu_utiliser))
read used total <<< $(free -m | grep Mem | awk '{print $3, $2}')
memoire_pourcent=$((used * 100 / total))
memoire_libre_pourcent=$((memoire_libre * 100 / total))
temp=$(cat /sys/class/thermal/thermal_zone0/temp)
temperature=$((temp / 1000))
#dt=$((disk_utiliser * 100 / total_disk))

#Affichage
echo -e "\033[0;35m\033[3m\033[1mRessources:\033[0m"
echo -e "\033[0;36m Uptime:$(uptime)\033[0m"
echo -e "\033[0;32m * CPU:\033[0m"
echo "    Nombre de coeurs: $nombre_cpu"
echo "    Charge du system: "
echo "      Charge moyenne sur 1 minute: $charge"
echo "      Processus actifs : $actif"
echo "    Utiliser: $cpu_utiliser%"
echo "    Libre: $cpu_libre%"
echo " "
echo -e "\033[0;32m * Memoire:\033[0m"
echo "    Totale: $total MB"
echo "    Utiliser: $memoire_utiliser MB ($memoire_pourcent%)"
echo "    Libre: $memoire_libre MB ($memoire_libre_pourcent%)"
echo "    Espace d'echange utiliser: $echange MB"
echo "    Cacher : $cache MB"
echo ""
echo -e "\033[0;32m * Disk:\033[0m"
echo "    Total: $total_disk"
echo "    Utiliser:$disk_utiliser ($disk_utiliser_pourcent%)"
echo "    Libre: $disk_libre"
echo ""
echo -e "\033[0;32m * Temprerature:\033[0m"
echo "    $temperature °C"
echo ""
echo -e "\033[0;32m * Batterie:\033[0m"
echo "    betterie: $(cat /sys/class/power_supply/BAT0/capacity)"
echo "    etat: $(cat /sys/class/power_supply/BAT0/status)"
echo ""
echo -e "\033[0;32m * Reseau:\033[0m"
echo "    IP:$(hostname -I | awk '{print $1}')"
echo "    debit reçu:$(cat /sys/class/net/wlan0/statistics/rx_bytes) Ko"
echo "    debit envoyer:$(cat /sys/class/net/wlan0/statistics/tx_bytes) Ko"

#Alerte
echo ""
echo "Alerte:"
 if [ "$cpu_utiliser" -gt 90 ]
  then
    echo -e "\033[0;31m ALERTE : cpu surcharge \033[0m"
 fi
 if [ "$memoire_pourcent" -gt 80 ]
  then
    echo -e "\033[31m ALERTE : ram presque saturer \033[0m"
 fi
 if [ "$disk_utiliser_pourcent" -gt 80 ]
  then
    echo -e "\033[0;31m ALERTE : disk saturer \033[0m"
 fi
 if [ "$temperature" -gt 80 ]
  then 
    echo -e "\033[31m ALERTE : Temperature critique \033[0m"
 fi
 if [ "$(cat /sys/class/power_supply/BAT0/capacity)" -lt 20 ]
  then
    echo -e "\033[31m ALERTE : Batterie prsque vide,vueillez brancher à une alimentation \033[0m"
 fi
