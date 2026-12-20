------------------------------- MODULE Servo -------------------------------
(* servo.c: start-up and dispensing, each taking an arbitrary finite time.  *)
(* For a prize that time includes the blinking text before the gates move.  *)
EXTENDS FirmwareVars

ServoReady    == started /\ ~servoBusy
ServoDispense == servoBusy' = TRUE /\ UNCHANGED started

ServoStep ==
    /\ \/ ~started /\ started' = TRUE /\ UNCHANGED servoBusy
       \/ started /\ servoBusy /\ servoBusy' = FALSE /\ UNCHANGED started
    /\ UNCHANGED <<pc, mainVars, iterVars, accountVars, eventVars, phoneVars, coinVars>>
============================================================================
