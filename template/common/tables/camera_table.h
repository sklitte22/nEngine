/* Camera modes: what a scene's camera can do (the engine's camera.h).
 * DEFINE_CAMERA(CAMERA_NAME, Function): the function is in cameras/.
 * A scene stores the line's number (the first is 0): add new ones at the end.
 * The editor's camera has "Open Camera Code" and "New Camera...". */
DEFINE_CAMERA(CAMERA_FOLLOW_TARGET, Camera_FollowTarget)
DEFINE_CAMERA(CAMERA_FIXED, Camera_Fixed)
