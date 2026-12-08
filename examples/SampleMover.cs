using Unigine;

public class SampleMover : Component
{
	[ShowInEditor]
	public float speed = 3.0f;

	[ShowInEditor]
	public bool isActive = true;

	[ShowInEditor]
	public int pulseCount = 3;

	private void Init()
	{
		Log.Message("SampleMover initialized\n");
	}

	private void Update()
	{
		if (isActive)
		{
			float step = speed * Game.IFps;
			node.Translate(0.0f, step, 0.0f);
		}
		else
		{
			return;
		}

		for (int i = 0; i < pulseCount; i++)
		{
			Log.Message("Pulse tick\n");
		}
	}
}
