package org.openswbf2.riderlink

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class LinkPollTest {
    private val first = PortEntry(24108, 53557, "3f9a0c2e7b1d4e8f9a0b1c2d3e4f5a6b")
    private val restarted = PortEntry(31560, 53601, "0a1b2c3d4e5f60718293a4b5c6d7e8f9")
    private val other = PortEntry(40112, 53702, "ffeeddccbbaa99887766554433221100")

    private fun decide(
        listed: List<PortEntry>,
        alive: Set<Long> = listed.map { it.pid }.toSet(),
        ended: Set<PortEntry> = emptySet(),
        sessionOpen: Boolean = false,
        chosen: Long? = null,
        lastEnd: SessionEnd? = null,
    ) = LinkPoll.decide(listed, ended, sessionOpen, chosen, lastEnd) { it in alive }

    @Test
    fun noLiveGameWaits() {
        assertEquals(PollDecision(emptyList(), null, LinkStatus.Waiting), decide(emptyList()))
        assertEquals(PollDecision(emptyList(), null, LinkStatus.Waiting), decide(listOf(first), alive = emptySet()))
    }

    @Test
    fun noLiveGameAfterAnEndShowsDisconnected() {
        assertEquals(
            PollDecision(emptyList(), null, LinkStatus.Disconnected(SessionEnd.Disconnected)),
            decide(emptyList(), lastEnd = SessionEnd.Disconnected),
        )
    }

    @Test
    fun oneLiveGameOpens() {
        assertEquals(PollDecision(listOf(first), first, null), decide(listOf(first)))
    }

    @Test
    fun openSessionOnlyUpdatesTheGamesList() {
        assertEquals(PollDecision(listOf(first, other), null, null), decide(listOf(other, first), sessionOpen = true))
    }

    @Test
    fun onlyAClosedSessionIsRetried() {
        assertFalse(LinkPoll.skipAfter(SessionEnd.Closed))
        assertTrue(LinkPoll.skipAfter(SessionEnd.Disconnected))
        assertTrue(LinkPoll.skipAfter(SessionEnd.WrongVersion(1)))
        assertTrue(LinkPoll.skipAfter(SessionEnd.Failed("refused")))
    }

    @Test
    fun reconnectsToARestartedGameAndSkipsTheEndedOne() {
        val end = SessionEnd.Disconnected
        assertEquals(PollDecision(listOf(first), first, null), decide(listOf(first)))
        assertTrue(LinkPoll.skipAfter(end))
        val ended = setOf(first)
        assertEquals(
            PollDecision(emptyList(), null, LinkStatus.Disconnected(end)),
            decide(listOf(first), ended = ended, lastEnd = end),
        )
        assertEquals(
            PollDecision(listOf(restarted), restarted, null),
            decide(listOf(first, restarted), alive = setOf(restarted.pid), ended = ended, lastEnd = end),
        )
        assertEquals(
            PollDecision(listOf(restarted), restarted, null),
            decide(listOf(first, restarted), ended = ended, lastEnd = end),
        )
    }

    @Test
    fun reconnectsToTheSameGameAfterAClosedSession() {
        assertFalse(LinkPoll.skipAfter(SessionEnd.Closed))
        assertEquals(PollDecision(listOf(first), first, null), decide(listOf(first), lastEnd = SessionEnd.Closed))
    }

    @Test
    fun severalGamesAskToChooseUnlessTheChosenOneIsLive() {
        val listed = listOf(other, first, restarted)
        val sorted = listOf(first, restarted, other)
        assertEquals(PollDecision(sorted, null, LinkStatus.Choose), decide(listed))
        assertEquals(PollDecision(sorted, null, LinkStatus.Choose), decide(listed, chosen = 99))
        assertEquals(PollDecision(sorted, restarted, null), decide(listed, chosen = restarted.pid))
        assertEquals(PollDecision(sorted, null, LinkStatus.Choose), decide(listed, lastEnd = SessionEnd.Closed))
    }

    @Test
    fun severalGamesWithTheChosenOneEndedLeaveOneToOpen() {
        val listed = listOf(first, other)
        assertEquals(
            PollDecision(listOf(other), other, null),
            decide(listed, ended = setOf(first), chosen = first.pid, lastEnd = SessionEnd.Disconnected),
        )
        assertEquals(
            PollDecision(listOf(first, other), null, LinkStatus.Choose),
            decide(listed + restarted, alive = setOf(first.pid, other.pid), chosen = restarted.pid),
        )
    }
}
