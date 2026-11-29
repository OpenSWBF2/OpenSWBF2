package org.openswbf2.riderlink

import com.intellij.openapi.project.Project
import com.jetbrains.rd.util.lifetime.LifetimeDefinition
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.lang.reflect.Proxy

class OpenSWBF2LogFilterTest {
    private val lifetime = LifetimeDefinition()

    private val project = Proxy.newProxyInstance(Project::class.java.classLoader, arrayOf(Project::class.java)) { _, method, _ ->
        throw UnsupportedOperationException(method.name)
    } as Project

    private val settings = OpenSWBF2LogPanelSettings(project)
    private val filter = OpenSWBF2LogFilter(lifetime.lifetime, settings)

    @After
    fun terminate() {
        lifetime.terminate()
    }

    private fun line(category: String?, verbosity: Verbosity?) = LogLine("", "", category, verbosity, "text")

    @Test
    fun hidingErrorsHidesErrorAndBugLines() {
        filter.addCategory("Net")
        assertTrue(filter.isMessageAllowed(line("Net", Verbosity.Error)))
        settings.showErrors = false
        assertFalse(filter.isMessageAllowed(line("Net", Verbosity.Error)))
        assertFalse(filter.isMessageAllowed(line("Net", Verbosity.Bug)))
        assertTrue(filter.isMessageAllowed(line("Net", Verbosity.Warning)))
        assertTrue(filter.isMessageAllowed(line("Net", Verbosity.Inform)))
    }

    @Test
    fun warningsAndMessagesHaveTheirOwnSwitches() {
        filter.addCategory("Net")
        settings.showWarnings = false
        assertFalse(filter.isMessageAllowed(line("Net", Verbosity.Warning)))
        assertTrue(filter.isMessageAllowed(line("Net", Verbosity.Inform)))
        settings.showMessages = false
        assertFalse(filter.isMessageAllowed(line("Net", Verbosity.Inform)))
        assertFalse(filter.isMessageAllowed(line("Net", Verbosity.Verbose)))
        assertFalse(filter.isMessageAllowed(line("Net", Verbosity.Fatal)))
        assertFalse(filter.isMessageAllowed(line("Net", null)))
        assertTrue(filter.isMessageAllowed(line("Net", Verbosity.Error)))
    }

    @Test
    fun aLineWhoseCategoryIsNotSelectedIsHidden() {
        filter.addCategory("Net")
        filter.addCategory("Lua")
        filter.toggleCategory("Lua", false)
        assertTrue(filter.isMessageAllowed(line("Net", Verbosity.Inform)))
        assertFalse(filter.isMessageAllowed(line("Lua", Verbosity.Inform)))
        assertFalse(filter.isMessageAllowed(line("Never", Verbosity.Inform)))
        assertFalse(filter.isCategorySelected("Lua"))
    }

    @Test
    fun toggleAllCategoriesSelectsAndClearsAll() {
        filter.addCategory("Net")
        filter.addCategory("Lua")
        filter.toggleAllCategories(false)
        assertFalse(filter.isCategorySelected("Net"))
        assertFalse(filter.isCategorySelected("Lua"))
        filter.toggleAllCategories(true)
        assertTrue(filter.isCategorySelected("Net"))
        assertTrue(filter.isCategorySelected("Lua"))
    }

    @Test
    fun aNewCategoryNotifiesTheAddedListenersOnce() {
        val added = arrayListOf<String>()
        filter.addOnCategoryAddedListener { added.add(it) }
        filter.addCategory("Net")
        filter.addCategory("Net")
        assertEquals(listOf("Net"), added)
    }

    @Test
    fun aNewCategoryStartsSelectedOnlyWhenAllCategoriesAreShown() {
        settings.showAllCategories = false
        filter.addCategory("Net")
        assertFalse(filter.isCategorySelected("Net"))
        settings.showAllCategories = true
        filter.addCategory("Lua")
        assertTrue(filter.isCategorySelected("Lua"))
    }

    @Test
    fun aLineWithNoCategoryIsFilteredAsTheNoCategoryCategory() {
        assertFalse(filter.isMessageAllowed(line(null, Verbosity.Inform)))
        filter.addCategory(LogLine.NO_CATEGORY)
        assertTrue(filter.isMessageAllowed(line(null, Verbosity.Inform)))
        filter.toggleCategory(LogLine.NO_CATEGORY, false)
        assertFalse(filter.isMessageAllowed(line(null, Verbosity.Inform)))
    }

    @Test
    fun settingAndCategoryChangesNotifyTheFilterListeners() {
        var changes = 0
        filter.addFilterChangedListener { changes++ }
        settings.showErrors = false
        settings.showErrors = false
        filter.toggleCategory("Net", true)
        assertEquals(2, changes)
        lifetime.terminate()
        settings.showErrors = true
        assertEquals(2, changes)
    }
}
