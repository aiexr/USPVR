#pragma once

// Types of input device
DefineEnum(InputDevice,
	Keyboard,
	Mouse,
	Controller)

typedef Ref<int32> MouseLockHandle;

/*
	Class that handles game keyboard (and soon controller input)
*/
class Input : Unique
{
public:
	DefineEnum(Button,
		BT_0,
		BT_1,
		BT_2,
		BT_3,
		FX_0,
		FX_1,
        BT_S, //Start Button
		LS_0Neg, // Left laser- 
		LS_0Pos, // Left laser+		(|---->)
		LS_1Neg, // Right laser-	(<----|)
		LS_1Pos, // Right laser+
		Back,
		Length)

	// Button delegates
	Delegate<Button, int32> OnButtonPressed;
	Delegate<Button, int32> OnButtonReleased;

#ifdef USC_HEADLESS
	// External input sources supply one frame of lane states and knob deltas.
	void Update(const std::array<bool, 6>& buttons, const std::array<float, 2>& knobs)
	{
		m_knobs = knobs;
		for (size_t i = 0; i < buttons.size(); ++i)
		{
			if (m_buttons[i] == buttons[i]) continue;
			m_buttons[i] = buttons[i];
			(buttons[i] ? OnButtonPressed : OnButtonReleased).Call(static_cast<Button>(i), 0);
		}
	}
	bool GetButton(Button button) const { return m_buttons.at(static_cast<size_t>(button)); }
	float GetInputLaserDir(uint32 index) const { return m_knobs.at(index); }

private:
	std::array<bool, 6> m_buttons{};
	std::array<float, 2> m_knobs{};
#else
	~Input();
	void Init(Graphics::Window& wnd);
	void Cleanup();

	// Poll/Update input
	void Update(float deltaTime);

	[[nodiscard]]
	bool GetButton(Button button) const;
	[[nodiscard]]
	float GetAbsoluteLaser(int laser) const;
	[[nodiscard]]
	bool Are3BTsHeld() const;
	[[nodiscard]]
	uint32 GetButtonBits() const;

	// Controller state as a string
	// Primarily used for debugging
	[[nodiscard]]
	String GetControllerStateString() const;

	// Returns a handle to a mouse lock, release it to unlock the mouse
	[[nodiscard]]
	MouseLockHandle LockMouse();

	// Event handlers
	virtual void OnKeyPressed(SDL_Scancode code, int32 delta);
	virtual void OnKeyReleased(SDL_Scancode code, int32 delta);
	virtual void OnMouseMotion(int32 x, int32 y);

	// Request laser input state
	[[nodiscard]]
	float GetInputLaserDir(uint32 laserIdx);

	// Request laser input state without sensitivity applied
	[[nodiscard]]
	float GetAbsoluteInputLaserDir(uint32 laserIdx);
	[[nodiscard]]
	static double CalculateRealMouseSens(double sensSetting);
	[[nodiscard]]
	static double EstimatePprFromSens(double sens);
	[[nodiscard]]
	static double CalculateSensFromPpr(double ppr);

private:
	void m_InitKeyboardMapping();
	void m_InitControllerMapping();
	void m_OnButtonInput(Button b, bool pressed, int32 delta);

	void m_OnGamepadButtonPressed(uint8 button, int32 delta);
	void m_OnGamepadButtonReleased(uint8 button, int32 delta);

	static const double mouseSensVars[3];

	int32 m_mouseLockIndex = 0;
	Vector<MouseLockHandle> m_mouseLocks;

	InputDevice m_laserDevice;
	InputDevice m_buttonDevice;

	bool m_buttonStates[(size_t)Button::Length];
	bool m_backComboHold = false;
	bool m_backComboInstant = false;
	bool m_backSent = false;
	float m_laserStates[2] = { 0.0f };
	float m_rawLaserStates[2] = { 0.0f };
	float m_rawKeyLaserStates[2] = { 0.0f };
	float m_prevLaserStates[2] = { 0.0f };
	float m_absoluteLaserStates[2] = { 0.0f };
	float m_comboHoldTimer = 0.0f;
	float m_laserDirections[2] = { 1.0f };

	// Keyboard bindings
	Multimap<int32, Button> m_buttonMap;
	float m_keySensitivity;
	float m_keyLaserReleaseTime;

	// Mouse bindings
	uint32 m_mouseAxisMapping[2] = { 0,1 };
	float m_mouseSensitivity;
	int32 m_lastMousePos[2];
	int32 m_mousePos[2];

	// Controller bindings
	Multimap<uint32, Button> m_controllerMap;
	uint32 m_controllerAxisMapping[2] = { 0,1 };
	float m_controllerSensitivity;
	float m_controllerDeadzone;
	bool m_controllerDirectMode;

	Ref<Gamepad> m_gamepad;

	Graphics::Window* m_window = nullptr;
#endif
};
