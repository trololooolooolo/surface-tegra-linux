-- 1080p at 50/60 frames/s cannot be decoded in time on the Tegra 4 (all four cores busy and
-- 40-50 % of the frames dropped at random, sound and picture apart).  For such a film the
-- decoder skips the frames nothing else refers to: ~24 evenly spaced frames/s, one core,
-- no dropped frames.  The decision has to be made before the decoder is created.
mp.add_hook('on_preloaded', 50, function()
    local fps = 0
    for _, t in ipairs(mp.get_property_native('track-list') or {}) do
        if t.type == 'video' and not t.albumart and (t['demux-fps'] or 0) > fps then
            fps = t['demux-fps']
        end
    end
    local skip = fps > 31 and 'nonref' or 'default'
    mp.set_property('vd-lavc-skipframe', skip)
    mp.msg.info(string.format('video %.2f frames/s, decoder skipframe=%s', fps, skip))
end)
