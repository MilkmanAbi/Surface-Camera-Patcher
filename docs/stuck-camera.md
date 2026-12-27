# The light that stayed on

Close the app that was using the camera, and sometimes the light stayed on. After that the camera didn't respond until the
laptop had been put to sleep and woken up.

## What we know

We never caught it happening by itself. 40 fast open and close rounds, Windows Camera opened, minimised and closed, an app
killed in the middle: the sensor powered down every time.

What fits is this. The driver sometimes stops sending frames without saying so. Our reader was waiting for one more frame
before it closed the camera. That frame never came, so it waited forever with the light on. Sleep resets the driver, which
ends the wait. That's a theory. What we could test is
a build that stalls on purpose, and there the fix below turns the light off every time we tried.

## What the app does now

1. If the reader doesn't stop within a second, the camera is shut down underneath it. In the stall test the sensor had lost
   power about two seconds after closing the window.
2. If that call hangs too, after five seconds the service restarts the Windows camera service and the app restarts itself.
   That takes about five seconds in total. An app that was using the camera loses the picture and has to open it again.
3. Once nobody is watching, the app asks Windows whether the sensor still has power. If it does nine seconds later, same as step 2.
4. If frames stop while you're watching, the camera is reopened after six seconds.
5. The virtual camera lets go of the real one if an app keeps it open but stops asking for pictures for three seconds.
   An app that has frozen completely can still hold it on, as with any camera. Closing that app turns it off.
6. No preview behind the lock screen.

Starts, stops and faults go in `%LOCALAPPDATA%\SurfaceCameraPatcher\log.txt`. If the light sticks again, that file is what we need.

To check the sensor's power yourself: Device Manager, the OmniVision device, Details, Power data. D0 is on, D3 is off.
