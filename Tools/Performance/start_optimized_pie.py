"""Open the optimized test lobby in two live floating PIE windows."""

import re
import time

import unreal


NEUTRAL = "/Engine/Maps/Entry"
LOBBY = "/Game/TestLevelFinal/L_Lobby"
MAIN = "/Game/MainLevel/Maps/MainLevel"


def package(world):
    name = world.get_path_name().split(".", 1)[0]
    return re.sub(r"/UEDPIE_\d+_", "/", name)


def local_players(expected_map):
    found = {}
    for world in unreal.EditorLevelLibrary.get_pie_worlds(False):
        if not world or package(world) != expected_map:
            continue
        controller = unreal.GameplayStatics.get_player_controller(world, 0)
        if not controller or not controller.is_local_controller() or min(controller.get_viewport_size()) <= 0:
            continue
        is_host = unreal.GameplayStatics.get_game_mode(world) is not None
        if is_host in found:
            return ()
        if is_host:
            state = unreal.GameplayStatics.get_game_state(world)
            if not state or len(state.player_array) != 2:
                continue
        found[is_host] = (world, controller)
    if len(found) != 2 or found[True][0] == found[False][0]:
        return ()
    return found[True], found[False]


def command(world, text, controller=None):
    unreal.SystemLibrary.execute_console_command(world, text, controller)


def world_role(controller):
    state = controller.get_editor_property("player_state")
    if state is None:
        return None
    exposed = getattr(state, "get_player_world", None)
    return exposed() if exposed else state.call_method("GetPlayerWorld", ())


def both_spawned():
    players = local_players(MAIN)
    roles = getattr(unreal, "PlayerWorld", None) or getattr(unreal, "EPlayerWorld", None)
    return bool(players and roles and all(
        controller.get_controlled_pawn() and world_role(controller) == expected
        for (_, controller), expected in zip(players, (roles.REALITY, roles.MIRROR))
    ))


class Startup:
    def __init__(self):
        switches = unreal.SystemLibrary.get_command_line().split()
        self.auto_roles = "-MSAReviewAutoRoles" in switches
        self.match_benchmark = "-MSAReviewMatchBenchmarkRender" in switches
        options = dict(switch.split("=", 1) for switch in switches if switch.startswith("-MSAReviewRender") and "=" in switch)
        self.render_size = (int(options["-MSAReviewRenderWidth"]), int(options["-MSAReviewRenderHeight"])) if options else None
        self.levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        self.editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
        self.handle = None
        self.started = None
        self.last_poll = 0.0
        self.roles_queued = False
        self.resized = False

    def install(self):
        settings = unreal.find_object(None, "/Script/UnrealEd.Default__LevelEditorPlaySettings")
        settings.set_editor_property("PlayNumberOfClients", 2)
        settings.set_editor_property("RunUnderOneProcess", True)
        settings.set_editor_property("GameGetsMouseControl", False)
        if self.match_benchmark:
            performance = unreal.find_object(None, "/Script/UnrealEd.Default__EditorPerformanceSettings")
            if performance:
                performance.set_editor_property("bThrottleCPUWhenNotForeground", False)
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def stop_watching(self):
        unreal.unregister_slate_post_tick_callback(self.handle)
        self.handle = None

    def tick(self, _delta):
        try:
            self.update()
        except Exception as error:
            self.stop_watching()
            unreal.log_error(f"Optimized PIE startup: {error}")

    def update(self):
        now = time.monotonic()
        if self.started is None:
            editor_world = self.editor.get_editor_world()
            if not editor_world or package(editor_world) != NEUTRAL:
                if not self.levels.load_level(NEUTRAL):
                    raise RuntimeError("Could not load the neutral editor map")
                editor_world = self.editor.get_editor_world()
            command(editor_world, "net.AllowPIESeamlessTravel 1")
            if self.match_benchmark:
                for setting in ("scalability 4", "sg.GlobalIlluminationQuality 2", "sg.ShadowQuality 2",
                                "r.ScreenPercentage 100", "r.DynamicRes.OperationMode 0",
                                "r.Editor.Viewport.OverridePIEScreenPercentage 0", "r.VSync 0", "r.VSyncEditor 0", "t.MaxFPS 0"):
                    command(editor_world, setting)
            command(editor_world, f"PIETravelBench.Start {LOBBY}.{LOBBY.rsplit('/', 1)[-1]}")
            self.started = now
            return

        if now - self.last_poll < 0.25:
            return
        self.last_poll = now
        if now - self.started > 120:
            self.stop_watching()
            unreal.log_warning("Optimized PIE startup could not confirm both players. The editor is still open.")
            return

        if self.roles_queued:
            if both_spawned():
                unreal.log("Optimized PIE: both MainLevel windows are ready.")
                self.stop_watching()
            return

        players = local_players(LOBBY)
        if not players:
            return
        world, host = players[0]
        if self.render_size and not self.resized:
            width, height = self.render_size
            command(world, f"PIETravelBench.SetViewportSize {width} {height}", host)
            self.resized = True
        if self.auto_roles:
            command(world, "PIETravelBench.SelectRoles", host)
            self.roles_queued = True
        else:
            unreal.log("Optimized PIE lobby: select Reality in the host window and Mirror in the client window.")
            self.stop_watching()


# Keep the editor open after the startup callback has handed control to the player.
unreal.EditorPythonScripting.set_keep_python_script_alive(True)
startup = Startup()
startup.install()
