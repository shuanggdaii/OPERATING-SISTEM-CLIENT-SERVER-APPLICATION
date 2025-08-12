#!/bin/bash
mkdir -p cli
rm -rf cli/*
rm -rf data/*
filename="cli/gen$RANDOM"
for((j=1;j<10;j++))
do
filesize=$RANDOM
filenamecur="${filename}${j}"
for((i=1;i<${filesize};i++))
do
	echo "$RANDOM" >> ${filenamecur}
done
done
clientcount=`ps -Al | grep "client" | wc -l`
for((i=1;i<10;i++))
do
filenamecur="${filename}${i}"
logname="cli/client${i}.log"
#server address 127.0.0.1 port 8005
./client 127.0.0.1 8005 ${filenamecur} $(($RANDOM%8+2)) 1  1>>${logname} 2>>${logname} &
done
clientnum=`ps -Al | grep "client" | wc -l`
while [ $clientnum -lt $clientcount ]
do
echo "wait client done."
clientnum=`ps -Al | grep "client" | wc -l`
done
for((j=1;j<10;j++))
do
filenamecur="${filename}${j}"
difc=0
for a in data/*
do
	difc=`diff ${filenamecur} ${a} | wc -l`
	if [[ "$difc" == "0" ]]
	then
		echo "file ${filenamecur} uploaded."
		break
	fi
done
if [[ $diff -ne 0 ]]
then
	echo "file  ${filenamecur} upload failed."
fi
done
