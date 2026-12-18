#pragma once

#include <RmlUi/Core/ConvolutionFilter.h>
#include <RmlUi/Core/FontEffect.h>
#include <RmlUi/Core/FontEffectInstancer.h>

/**
    A concrete font effect for rendering Gaussian blurred text.
 */

class UiBlurEffect : public Rml::FontEffect {
public:
	UiBlurEffect();
	virtual ~UiBlurEffect();

	bool Initialise(float width_dp);
	bool InitialisePx(float width_px);

	static void SetDpRatio(float ratio);

	bool HasUniqueTexture() const override;

	bool GetGlyphMetrics(Rml::Vector2i& origin, Rml::Vector2i& dimensions, const Rml::FontGlyph& glyph) const override;

	void GenerateGlyphTexture(Rml::byte* destination_data, Rml::Vector2i destination_dimensions, int destination_stride, const Rml::FontGlyph& glyph) const override;

private:
	bool Initialise(int width) const;
	int ResolveWidth() const;

	float width_dp;
	mutable int width;
	mutable Rml::ConvolutionFilter filter_x, filter_y;
};

/**
    A concrete font effect instancer for the blur effect.
 */

class UiBlurEffectInstancer : public Rml::FontEffectInstancer {
public:
	UiBlurEffectInstancer();
	virtual ~UiBlurEffectInstancer();

	Rml::SharedPtr<Rml::FontEffect> InstanceFontEffect(const Rml::String& name, const Rml::PropertyDictionary& properties) override;

private:
	struct Instance {
		float width;
		Rml::Unit unit;
		Rml::Colourb color;
		Rml::SharedPtr<Rml::FontEffect> font_effect;
	};

	Rml::PropertyId id_width, id_color;
	bool mbWarned;
	Rml::Vector<Instance> instances;
};
