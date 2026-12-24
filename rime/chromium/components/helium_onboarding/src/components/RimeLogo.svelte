<!-- You can use, redistribute, and/or modify this source code under
     the terms of the GPL-3.0 license that can be found in the LICENSE file. -->

<!-- Rime's iceberg mark, from resources/branding, in place of Helium's
     logo. It takes the same props as HeliumLogo from @imput/helium-prism. It
     is drawn in frost, as on the new tab page: logo-frost.svg's ice gradient
     on a dark page and its deeper version on a light one. -->
<script lang="ts">
    import type { ClassValue } from "svelte/elements";

    type Props = {
        height?: string;
        class?: ClassValue;
    };

    let { height = "28px", class: className }: Props = $props();

    // Each logo on the page needs its own gradient id.
    const uid = $props.id();
    const gradientId = `rime-frost-${uid}`;
</script>

<span class={["rime-logo", className]} style:height aria-hidden="true">
    <svg xmlns="http://www.w3.org/2000/svg" viewBox="0 9 100 82.5">
        <defs>
            <linearGradient id={gradientId} x1="0" y1="0" x2="0" y2="1">
                <stop offset="0" class="frost-top" />
                <stop offset="1" class="frost-bottom" />
            </linearGradient>
        </defs>
        <path
            fill="url(#{gradientId})"
            d="M0.76 68.94L13.83 39.99A7.92 7.92 0 0 1 25.87 36.97L28.2 38.76A7.92 7.92 0 0 0 39.72 36.7L53.5 14.78A11.08 11.08 0 0 1 72.85 15.83L99.14 69.86A7.12 7.12 0 0 1 95.1 79.7L66.35 89.79A10.55 10.55 0 0 1 60.72 90.17L5.81 78.84A7.12 7.12 0 0 1 0.76 68.94Z"
        />
    </svg>
</span>

<style>
    .rime-logo {
        display: inline-flex;
        flex: 0 0 auto;
        width: auto;
    }

    .rime-logo svg {
        display: block;
        width: auto;
        height: 100%;
    }

    /* The deeper frost, for a light page. */
    .frost-top {
        stop-color: #8ccbe0;
    }

    .frost-bottom {
        stop-color: #2a84a4;
    }

    @media (prefers-color-scheme: dark) {
        .frost-top {
            stop-color: #eaf7fc;
        }

        .frost-bottom {
            stop-color: #8ec9dd;
        }
    }
</style>
