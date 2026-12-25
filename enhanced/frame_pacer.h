// frame_pacer.h: the built-in low latency mode's decision (P0103; docs/low-latency.md), from black-ops-2-decomp: when a
// frame may start so that it is submitted just as the GPU finishes the one before, instead of waiting behind it with input
// that is getting old. The same aim as the vendors' modes, from what every GPU tells: when each frame was submitted and finished.
//
// A frame also waits on the CPU, behind the one before it: at the hand-off for the render thread to come back from its
// present call, and in the render thread for a free frame slot. Those waits are left out of the measurements, or a frame
// that queued would look like one that took long to make, and be started early to queue again.
//
// All times are microseconds on one clock. Freestanding: no C library.
#pragma once

struct FramePacer
{
	struct Measure
	{
		double average, spread;  // and the average distance from it
		int count;

		void Add(double value)
		{
			if (count == 0)
				average = value;
			const double weight = count < 8 ? 0.4 : 0.1;
			const double distance = value < average ? average - value : value - average;
			spread += (distance - spread) * weight;
			average += (value - average) * weight;
			if (count < 1000)
				++count;
		}
	};

	enum { KEPT = 8 };       // submissions remembered: more than the renderer ever has on their way
	double submitted[KEPT];  // when each of the last frames was submitted
	unsigned submittedCount;
	double finished;         // when the last finished frame finished: the GPU can't have begun the next one before it
	unsigned finishedCount;
	double presentStart, presentEnd;  // the last present call (under way while the start is the later one)
	Measure front;           // a frame's work before it is handed to the render thread
	Measure work;            // all its work on the CPU, up to its submission: what it spent waiting left out
	Measure gpu;             // its time on the GPU alone
	Measure present;         // how long the present call holds the render thread

	static bool Plausible(double time)  // (a frame that took a quarter of a second was loading, not playing)
	{
		return time > 0 && time < 250000.0;
	}

	// The frame is ready for the render thread, `took` after its start.
	void HandedOver(double took)
	{
		if (Plausible(took))
			front.Add(took);
	}

	// A frame's work reached the GPU's queue. `took`: how long the CPU worked on it, 0 when that isn't known (one that
	// isn't the game's own, a loading screen's).
	void Submitted(double now, double took)
	{
		if (Plausible(took))
			work.Add(took);
		submitted[submittedCount++ % KEPT] = now;
	}

	// The oldest submitted frame not yet seen to finish has, at `at`. Frames finish in the order they are submitted.
	void Finished(double at)
	{
		if (finishedCount == submittedCount)
			return;
		if (submittedCount - finishedCount <= KEPT)
		{
			const double sent = submitted[finishedCount % KEPT];
			const double began = sent > finished ? sent : finished;
			if (Plausible(at - began))
				gpu.Add(at - began);
		}
		finished = at;
		++finishedCount;
	}

	void PresentStarts(double now) { presentStart = now; }
	void PresentReturned(double now)
	{
		if (now >= presentStart && now - presentStart < 250000.0)
			present.Add(now - presentStart);
		presentEnd = now;
	}

	// When the next frame should start: now, or later when it would be kept waiting. The margins keep the GPU fed when a frame
	// takes longer than usual to make. `coming`: frames recorded and about to be submitted (0 or 1).
	double NextStart(double now, unsigned coming) const
	{
		if (submittedCount - finishedCount > KEPT || work.count < 4 || gpu.count < 4 || front.count < 4)
			return now;
		double start = now;
		// so that it is submitted as the GPU finishes everything before it
		if (submittedCount - finishedCount + coming != 0)
		{
			double finish = finished;
			for (unsigned i = finishedCount; i != submittedCount; ++i)
			{
				const double sent = submitted[i % KEPT];
				finish = (sent > finish ? sent : finish) + gpu.average;
			}
			for (unsigned i = 0; i != coming; ++i)
				finish = (now > finish ? now : finish) + gpu.average;
			const double at = finish - work.average - 200.0 - 1.5 * (work.spread + gpu.spread);
			start = at > start ? at : start;
		}
		// and handed over as the render thread returns from presenting the last one, which holds the hand-off up
		if (present.count >= 4 && (coming != 0 || presentStart > presentEnd))
		{
			const double free = (coming != 0 ? now : presentStart) + present.average;
			const double at = free - front.average - 200.0 - 1.5 * (front.spread + present.spread);
			start = at > start ? at : start;
		}
		// never a wait longer than two frames, whatever the averages say
		const double latest = now + 2.0 * (gpu.average > present.average ? gpu.average : present.average);
		return start > latest ? latest : start;
	}
};
